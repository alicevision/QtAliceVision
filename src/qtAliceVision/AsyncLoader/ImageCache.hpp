#pragma once

#include <aliceVision/image/Image.hpp>
#include <aliceVision/image/pixelTypes.hpp>
#include <aliceVision/image/io.hpp>
#include <aliceVision/image/imageAlgo.hpp>

#include <aliceVision/system/Logger.hpp>
#include <aliceVision/utils/filesIO.hpp>

#include <boost/functional/hash.hpp>

#include <cmath>

namespace qtAliceVision {
/**
 * @brief A struct used to identify a cached image using its file description, color type info and downscale level.
 */
struct CacheKey
{
    std::string filename;
    int nbChannels;
    oiio::TypeDesc::BASETYPE typeDesc;
    double resizeRatio;
    std::time_t lastWriteTime;

    CacheKey(const std::string& path, int nchannels, oiio::TypeDesc::BASETYPE baseType, double ratio, std::time_t time)
      : filename(path),
        nbChannels(nchannels),
        typeDesc(baseType),
        resizeRatio(ratio),
        lastWriteTime(time)
    {}

    bool operator==(const CacheKey& other) const
    {
        return (filename == other.filename && nbChannels == other.nbChannels && typeDesc == other.typeDesc && resizeRatio == other.resizeRatio &&
                lastWriteTime == other.lastWriteTime);
    }
};

struct CacheKeyHasher
{
    std::size_t operator()(const CacheKey& key) const noexcept
    {
        std::size_t seed = 0;
        boost::hash_combine(seed, key.filename);
        boost::hash_combine(seed, key.nbChannels);
        boost::hash_combine(seed, key.typeDesc);
        boost::hash_combine(seed, key.resizeRatio);
        boost::hash_combine(seed, key.lastWriteTime);
        return seed;
    }
};

/**
 * @brief A class to support shared pointers for all types of images.
 */
class CacheValue
{
  public:
    template<typename TPix>
    CacheValue(unsigned frameId, std::shared_ptr<aliceVision::image::Image<TPix>> img, bool missingFile, bool loadError)
      : _vimg(img),
        _frameId(frameId),
        _missingFile(missingFile),
        _loadError(loadError)
    {}

  public:
    /**
     * @brief Template method to get a shared pointer to the image with pixel type given as template argument.
     * @note At most one of the generated methods will provide a non-null pointer.
     * @return shared pointer to an image with the pixel type given as template argument
     */
    template<typename TPix>
    std::shared_ptr<aliceVision::image::Image<TPix>> get() const
    {
        return std::get<std::shared_ptr<aliceVision::image::Image<TPix>>>(_vimg);
    }

    unsigned getOriginalWidth() const { return _originalWidth; }

    unsigned getOriginalHeight() const { return _originalHeight; }

    void setOriginalWidth(unsigned width) { _originalWidth = width; }

    void setOriginalHeight(unsigned height) { _originalHeight = height; }

    oiio::ParamValueList& getMetadatas() { return _metadatas; }

    unsigned getFrameId() const { return _frameId; }

    /**
     * @brief Count the number of usages of the wrapped shared pointer.
     * @return the use_count of the wrapped shared pointer if there is one, otherwise 0
     */
    long int useCount() const
    {
        return std::visit([](const auto& arg) -> long int { return arg.use_count(); }, _vimg);
    }

    /**
     * @brief Retrieve the memory size (in bytes) of the wrapped image.
     * @return the memory size of the wrapped image if there is one, otherwise 0
     */
    unsigned long long int memorySize() const
    {
        return std::visit([](const auto& arg) -> unsigned long long int { return arg->memorySize(); }, _vimg);
    }

    /**
     * @brief did the load failed ?
     * @return true if something bad happened during the loading
     */
    bool hadErrorOnLoad() const { return _loadError; }

    /**
     * @brief is the file requested missing ?
     * @return true if the file doesn't exist
     */
    bool isFileMissing() const { return _missingFile; }

  private:
    std::variant<std::shared_ptr<aliceVision::image::Image<unsigned char>>,
                 std::shared_ptr<aliceVision::image::Image<float>>,
                 std::shared_ptr<aliceVision::image::Image<aliceVision::image::RGBColor>>,
                 std::shared_ptr<aliceVision::image::Image<aliceVision::image::RGBAColor>>,
                 std::shared_ptr<aliceVision::image::Image<aliceVision::image::RGBfColor>>,
                 std::shared_ptr<aliceVision::image::Image<aliceVision::image::RGBAfColor>>>
      _vimg;

    unsigned _originalWidth;
    unsigned _originalHeight;
    oiio::ParamValueList _metadatas;
    unsigned _frameId;
    bool _loadError;
    bool _missingFile;
};

/**
 * @brief A struct to store information about the cache current state and usage.
 */
class CacheInfo
{
  public:
    CacheInfo(unsigned long int maxSize)
      : _maxSize(maxSize)
    {}

    void incrementCache()
    {
        const std::scoped_lock<std::mutex> lockPeek(_mutex);
        _nbLoadFromCache++;
    }

    void incrementDisk()
    {
        const std::scoped_lock<std::mutex> lock(_mutex);
        _nbLoadFromDisk++;
    }

    unsigned long long int getCapacity() const
    {
        const std::scoped_lock<std::mutex> lock(_mutex);
        return _maxSize;
    }

    void update(const std::unordered_map<CacheKey, CacheValue, CacheKeyHasher>& images)
    {
        std::scoped_lock<std::mutex> lock(_mutex);

        _contentSize = 0;
        for (const auto& [key, value] : images)
        {
            _contentSize += value.memorySize();
            _nbImages++;
        }
    }

    std::size_t getAvailableSize() const
    {
        const std::scoped_lock<std::mutex> lock(_mutex);

        if (_maxSize <= _contentSize)
        {
            return 0;
        }

        return _maxSize - _contentSize;
    }

    bool isSmallEnough(std::size_t value) const
    {
        const std::scoped_lock<std::mutex> lock(_mutex);

        return (_contentSize + value < _maxSize);
    }

    unsigned long long int getContentSize() const
    {
        const std::scoped_lock<std::mutex> lock(_mutex);
        return _contentSize;
    }

    int getLoadFromDisk() const
    {
        const std::scoped_lock<std::mutex> lock(_mutex);
        return _nbLoadFromDisk;
    }

    void setMaxMemory(unsigned long long int maxSize)
    {
        std::scoped_lock<std::mutex> lock(_mutex);
        _maxSize = maxSize;
    }

    /// memory usage limits
    unsigned long long int _maxSize;

    /// current state of the cache
    int _nbImages = 0;
    unsigned long long int _contentSize = 0;

    /// usage statistics
    int _nbLoadFromDisk = 0;
    int _nbLoadFromCache = 0;
    int _nbRemoveUnused = 0;

    mutable std::mutex _mutex;
};

class ImageCache
{
  public:
    using uptr = std::unique_ptr<ImageCache>;

  public:
    /**
     * @brief Create a new image cache by defining memory usage limits and image reading options.
     * @param[in] maxSize the cache maximal size (in bytes)
     * @param[in] options the reading options that will be used when loading images through this cache
     */
    ImageCache(unsigned long maxSize, const aliceVision::image::ImageReadOptions& options);

    /**
     * @brief Destroy the cache and the unused images it contains.
     */
    ~ImageCache();

    /// make image cache class non-copyable
    ImageCache(const ImageCache&) = delete;
    ImageCache& operator=(const ImageCache&) = delete;

    /**
     * @brief Retrieve a cached image at a given downscale level.
     * @note This method is thread-safe.
     * @param[in] filename the image's filename on disk
     * @param[in] frameId additional data
     * @param[in] resizeRatio the resize ratio of the image
     * @param[in] cachedOnly if true, only return images that are already in the cache
     * @return a shared pointer to the cached image
     */
    template<typename TPix>
    std::optional<CacheValue> get(const std::string& filename, unsigned frameId, double resizeRatio = 1.0, bool cachedOnly = false);

    /**
     * @brief Check if an image at a given downscale level is currently in the cache.
     * @note This method is thread-safe.
     * @param[in] filename the image's filename on disk
     * @param[in] resizeRatio  the resize ratio of the image
     * @return whether or not the cache currently contains the image
     */
    template<typename TPix>
    bool contains(const std::string& filename, double resizeRatio = 1.0) const;

    /**
     * Ask for more room, by deleting the LRU items which are not used
     * @param requestedSize the required size for the new image
     * @param toAdd the key of the image to add after cleanup
     */
    void cleanup(std::size_t requestedSize, const CacheKey& toAdd);

    /**
     * @return information on the current cache state and usage
     */
    inline const CacheInfo& info() const { return _info; }

    /**
     * @return the image reading options of the cache
     */
    inline const aliceVision::image::ImageReadOptions& readOptions() const { return _options; }

    /**
     * @brief update the cache max memory
     * @param maxSize the value to store
     */
    void updateMaxMemory(unsigned long long int maxSize);

    /**
     * @brief get the cache max memory
     * @return the cache max memory
    */
    unsigned long long int getMaxMemory();

    /**
     * @brief set the reference frame ID
     * @param referenceFrameId the value to store
     */
    void setReferenceFrameId(int referenceFrameId);

  private:
    /**
     * @brief Load a new image corresponding to the given key and add it as a new entry in the cache.
     * @param[in] key the key used to identify the entry in the cache
     * @param[in] frameId additional data
     */
    template<typename TPix>
    std::optional<CacheValue> load(const CacheKey& key, unsigned frameId);

    CacheInfo _info;
    aliceVision::image::ImageReadOptions _options;

    // Set of images stored and indexed by CacheKey
    std::unordered_map<CacheKey, CacheValue, CacheKeyHasher> _imagePtrs;
    mutable std::mutex _mutexAccessImages;

    // Reference frame Id used to compute the next image to remove
    // This should be equal to the currently displayed image
    std::atomic<int> _referenceFrameId;
};

/**
 * @brief Get the last write time of a file without ever throwing.
 * @param[in] filename the file path
 * @return the last write time, or 0 if the file does not exist or cannot be queried
 * @note aliceVision::utils::getLastWriteTime may throw (e.g. on Windows for a path that is not valid UTF-8):
 *       the cache treats such a path as a missing file instead.
 */
inline std::time_t getLastWriteTimeNoThrow(const std::string& filename) noexcept
{
    try
    {
        return aliceVision::utils::getLastWriteTime(filename);
    }
    catch (...)
    {
        return 0;
    }
}

// Since some methods in the ImageCache class are templated
// their definition must be given in this header file

template<typename TPix>
std::optional<CacheValue> ImageCache::get(const std::string& filename, unsigned frameId, double resizeRatio, bool cachedOnly)
{
    // A NaN ratio would make the cache key never equal to itself: reject non-finite ratios too
    if (!std::isfinite(resizeRatio) || resizeRatio < 1e-12)
    {
        return std::nullopt;
    }

    // Build lookup key
    using TInfo = aliceVision::image::ColorTypeInfo<TPix>;
    auto lastWriteTime = getLastWriteTimeNoThrow(filename);
    CacheKey keyReq(filename, TInfo::size, TInfo::typeDesc, resizeRatio, lastWriteTime);

    // find the requested image in the cached images
    {
        std::scoped_lock<std::mutex> lockImages(_mutexAccessImages);
        auto it = _imagePtrs.find(keyReq);
        if (it != _imagePtrs.end())
        {
            return it->second;
        }
    }

    if (cachedOnly)
    {
        return std::nullopt;
    }

    // Load image and add to cache if possible
    return load<TPix>(keyReq, frameId);
}

template<typename TPix>
std::optional<CacheValue> ImageCache::load(const CacheKey& key, unsigned frameId)
{
    // Increment disk access stats
    // This is incremented whatever happens next
    _info.incrementDisk();

    aliceVision::image::Image<TPix> img;
    auto resized = std::make_shared<aliceVision::image::Image<TPix>>();

    int width = 0;
    int height = 0;
    oiio::ParamValueList metadatas;

    bool loadError = false;
    bool missingFile = false;

    // First check if the files exists on disk
    // LastWriteTime equals 0 if the file doesn't exist
    if (key.lastWriteTime == 0)
    {
        missingFile = true;
        loadError = true;
    }
    else
    {
        // If the file exist, then try to load it.
        // The downscale is part of the protected block: it allocates and may throw too.
        try
        {
            // Retrieve metadatas
            metadatas = aliceVision::image::readImageMetadata(key.filename, width, height);

            // load image from disk
            readImage(key.filename, img, _options);

            // Compute new size, make sure the size is at least 1
            double dw = key.resizeRatio * double(img.width());
            double dh = key.resizeRatio * double(img.height());
            int tw = static_cast<int>(std::max(1, int(std::ceil(dw))));
            int th = static_cast<int>(std::max(1, int(std::ceil(dh))));

            // Size in bytes of the resized image: sizeof(TPix) is the pixel size,
            // whereas ColorTypeInfo::size is only the channel count.
            // Computed in std::size_t, as the product overflows an int for large images.
            cleanup(static_cast<std::size_t>(tw) * static_cast<std::size_t>(th) * sizeof(TPix), key);

            // apply downscale
            aliceVision::imageAlgo::resizeImage(tw, th, img, *resized);
        }
        catch (...)
        {
            loadError = true;

            // Never keep a partially resized image
            resized = std::make_shared<aliceVision::image::Image<TPix>>();
        }
    }

    // create wrapper around shared pointer
    // Note that we store cache item even on problem to not repeat trials
    CacheValue value(frameId, resized, missingFile, loadError);

    // Add additional information about the image
    value.setOriginalHeight(static_cast<unsigned int>(height));
    value.setOriginalWidth(static_cast<unsigned int>(width));
    value.getMetadatas() = metadatas;

    // Store image in map
    {
        std::scoped_lock<std::mutex> lockImages(_mutexAccessImages);

        _imagePtrs.insert({key, value});
        _info.update(_imagePtrs);
    }

    return value;
}

template<typename TPix>
bool ImageCache::contains(const std::string& filename, double resizeRatio) const
{
    std::scoped_lock<std::mutex> lockKeys(_mutexAccessImages);

    using TInfo = aliceVision::image::ColorTypeInfo<TPix>;
    auto lastWriteTime = getLastWriteTimeNoThrow(filename);
    CacheKey keyReq(filename, TInfo::size, TInfo::typeDesc, resizeRatio, lastWriteTime);
    auto it = _imagePtrs.find(keyReq);

    bool found = (it != _imagePtrs.end());

    return found;
}

}  // namespace qtAliceVision
