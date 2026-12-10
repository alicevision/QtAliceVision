#pragma once

#include <QObject>
#include <QRunnable>
#include <QSemaphore>
#include <QThreadPool>

#include <atomic>
#include <QVariantList>

#include <qtAliceVision/AsyncLoader/ImageCache.hpp>

namespace qtAliceVision {
namespace imgserve {

class AsyncFetcher : public QObject, public QRunnable
{
    Q_OBJECT

  public:
    AsyncFetcher();
    ~AsyncFetcher();

    /**
     * @brief Cache object is created externally.
     * Pass it to the Fetcher for use (Fetcher get ownership)
     * @param cache the cache object to store
     */
    void setCache(ImageCache::uptr&& cache);

    /**
     * @brief set the image sequence
     * The image sequence is a list of image paths which is ordered
     * The Fetcher must not be in asynchronous mode for this function to work
     * As such, the _sequence object is only used in read mode during async mode.
     */
    void setSequence(const std::vector<std::string>& paths);

    /**
     * @brief update the resize ratio of the image
     * @param ratio the coefficient of resize of the loaded images,
     *        clamped to [0.001, 1]. A non-finite value is ignored and the previous ratio is kept.
     */
    void setResizeRatio(double ratio);

    /**
     * @brief Do we enable prefetching ? Means that we are prefetching next frames
     * in the sequence before asked.
     * @param prefetch true if prefetching is activated
     */
    void setPrefetching(bool prefetch);

    /**
     * @brief Do we enable prefetching ? Means that we are prefetching next frames
     * in the sequence before asked.
     * @return true if prefetching is activated
     */
    bool getPrefetching();

    /**
     * @brief retrieve a frame from the cache in both sync and async mode
     * @param path the image path, usually contained in _sequence.
     * @param image the result image pointer
     * @param metadatas the image metadatas found in the file
     * @param originalWidth the image width before the resize
     * @param originalHeight the image height before the resize
     * @param missingFile the image cache entry indicates a missing file
     * @param loadingError the image cache entry indicates a file loading error
     * @return true if the image was succesfully found in the cache
     * @note In async mode, a path outside _sequence is loaded synchronously on the calling thread:
     *       the worker only fetches sequence frames and would never load it.
     */
    bool getFrame(const std::string& path,
                  std::shared_ptr<aliceVision::image::Image<aliceVision::image::RGBAfColor>>& image,
                  oiio::ParamValueList& metadatas,
                  std::size_t& originalWidth,
                  std::size_t& originalHeight,
                  bool& missingFile,
                  bool& loadingError);

    /**
     * @brief Start the asynchronous mode by queuing this fetcher in the given thread pool.
     * @param pool the thread pool which will run the fetcher
     * @warning The fetcher must not be running: the caller must have called stopAsync()
     *          and waited on the thread pool before.
     * @note The asynchronous state is set before queuing, so a stopAsync() call made
     *       before run() actually starts is honored.
     */
    void startAsync(QThreadPool& pool);

    /**
     * @brief Internal function for QT to run the asynchronous mode.
     * @note Use startAsync() instead of queuing the fetcher directly in a thread pool.
     */
    Q_SLOT void run() override;

    /**
     * @brief stop asynchronous mode
     * The caller have to wait on the thread pool to guarantee the effective end
     */
    void stopAsync();

    bool isAsync() const { return _isAsynchronous; }

    /**
     * @brief get the cache content size in bytes
     * @return the cache content size in bytes
     */
    std::size_t getCacheSize() const;

    /**
     * @brief get the number of images loaded
     * @return the count of images loaded since the creation of the cache object
     */
    std::size_t getDiskLoads() const;

    /**
     * @brief update maxMemory for the cache
     * @param maxMemory the number of bytes allowed in the cache
     */
    void updateCacheMemory(std::size_t maxMemory);

    /**
     * @brief update maxMemory for the cache
     * @return the number of bytes allowed in the cache
     */
    std::size_t getCacheMemory();

    /**
     * @brief get a list of regions containing the image frames
     * @return a list of two values (begin, end)
     */
    QVariantList getCachedFrames() const;

  public:
    Q_SIGNAL void onAsyncFetchProgressed();

  private:
    ImageCache::uptr _cache;

    std::vector<std::string> _sequence;
    std::unordered_map<std::string, unsigned> _pathToSeqId;

    QAtomicInt _currentIndex;
    QAtomicInt _isAsynchronous;
    QAtomicInt _isPrefetching;
    QAtomicInt _requestSynchronous;

    std::atomic<double> _resizeRatio;
    QSemaphore _semLoop;
};

}  // namespace imgserve
}  // namespace qtAliceVision
