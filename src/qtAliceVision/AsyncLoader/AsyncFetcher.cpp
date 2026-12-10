#include <qtAliceVision/AsyncLoader/AsyncFetcher.hpp>

#include <QDebug>
#include <QPoint>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>

using namespace aliceVision;

namespace qtAliceVision {
namespace imgserve {

AsyncFetcher::AsyncFetcher()
{
    _resizeRatio = 0.001;
    _isAsynchronous = false;
    _isPrefetching = false;
    _requestSynchronous = false;
}

AsyncFetcher::~AsyncFetcher() {}

void AsyncFetcher::setSequence(const std::vector<std::string>& paths)
{
    // Sequence can't be changed while thread is running
    if (_isAsynchronous)
    {
        return;
    }

    _sequence = paths;
    _currentIndex = 0;

    // Forget the previous sequence: a stale path would map to an index
    // that may be out of the bounds of the new sequence.
    _pathToSeqId.clear();

    for (unsigned idx = 0; idx < _sequence.size(); idx++)
    {
        _pathToSeqId[_sequence[idx]] = idx;
    }
}

void AsyncFetcher::setResizeRatio(double ratio)
{
    // NaN never compares equal: every cache lookup would miss and reload the image forever
    if (!std::isfinite(ratio))
    {
        qWarning() << "[QtAliceVision] AsyncFetcher: ignoring the non-finite resize ratio" << ratio;
        return;
    }

    // A null or negative ratio would never load anything
    constexpr double minResizeRatio = 0.001;
    _resizeRatio = std::clamp(ratio, minResizeRatio, 1.0);
}

void AsyncFetcher::setPrefetching(bool prefetch)
{
    _isPrefetching = prefetch;

    if (_isPrefetching)
    {
        // Make sure we're not waiting for new source
        _semLoop.release(1);
    }
}

bool AsyncFetcher::getPrefetching()
{
    return _isPrefetching;
}

void AsyncFetcher::setCache(ImageCache::uptr&& cache)
{
    // Cache can't be changed while thread is running
    if (_isAsynchronous)
    {
        return;
    }
    _cache = std::move(cache);
}

void AsyncFetcher::startAsync(QThreadPool& pool)
{
    // The state is set here, on the caller's thread, before the runnable is queued:
    // a stopAsync() issued before run() actually starts is therefore never lost.
    _requestSynchronous = false;
    _isAsynchronous = true;
    pool.start(this);
}

void AsyncFetcher::run()
{
    using namespace std::chrono_literals;

    std::size_t previousCacheSize = getDiskLoads();

    while (!_requestSynchronous)
    {
        // Lock the thread until someone ask something
        if (!_semLoop.tryAcquire(1, QDeadlineTimer(1s)))
        {
            continue;
        }

        // We may have been woken up by stopAsync()
        if (_requestSynchronous)
        {
            break;
        }

        // Any exception escaping run() would terminate the application:
        // a failing frame must never stop the fetching loop.
        try
        {
            const int size = static_cast<int>(_sequence.size());
            if (size == 0)
            {
                continue;
            }

            // Read the shared index once, and never trust it blindly
            const int observedIndex = _currentIndex.loadAcquire();
            const int index = (observedIndex >= 0 && observedIndex < size) ? observedIndex : 0;

            // Load in cache
            if (_cache)
            {
                _cache->get<image::RGBAfColor>(_sequence[static_cast<std::size_t>(index)], static_cast<unsigned int>(index), _resizeRatio.load(), false);
            }

            if (_isPrefetching)
            {
                const int nextIndex = (index + 1 < size) ? index + 1 : 0;

                // Only advance if getFrame() did not move the current index meanwhile,
                // otherwise the next iteration starts from the newly requested frame.
                _currentIndex.testAndSetOrdered(observedIndex, nextIndex);

                _semLoop.release(1);
            }
        }
        catch (const std::exception& e)
        {
            qWarning() << "[QtAliceVision] AsyncFetcher: error while fetching a frame:" << e.what();
        }
        catch (...)
        {
            qWarning() << "[QtAliceVision] AsyncFetcher: unknown error while fetching a frame.";
        }

        std::this_thread::sleep_for(1ms);

        std::size_t cacheSize = getDiskLoads();
        if (cacheSize != previousCacheSize)
        {
            previousCacheSize = cacheSize;
            Q_EMIT onAsyncFetchProgressed();
        }
    }

    _isAsynchronous = false;
}

void AsyncFetcher::stopAsync()
{
    _requestSynchronous = true;

    // Wake the thread so that it does not wait for the semaphore timeout before stopping
    _semLoop.release(1);
}

void AsyncFetcher::updateCacheMemory(std::size_t maxMemory)
{
    if (_cache)
    {
        _cache->updateMaxMemory(maxMemory);
    }
}

std::size_t AsyncFetcher::getCacheMemory()
{
    return (_cache)?_cache->getMaxMemory():0;
}

std::size_t AsyncFetcher::getCacheSize() const 
{
    return (_cache) ? static_cast<std::size_t>(_cache->info().getContentSize()) : 0; 
}

std::size_t AsyncFetcher::getDiskLoads() const { 
    return (_cache) ? static_cast<std::size_t>(_cache->info().getLoadFromDisk()) : 0; 
}

QVariantList AsyncFetcher::getCachedFrames() const
{
    QVariantList intervals;

    if (!_cache)
    {
        return intervals;
    }

    // Accumulator variables
    auto region = std::make_pair(-1, -1);
    bool regionOpen = false;

    size_t size = _sequence.size();

    {
        // Build cached frames intervals
        for (std::size_t i = 0; i < size; ++i)
        {
            const int frame = static_cast<int>(i);

            // Check if current frame is in cache
            if (_cache->contains<aliceVision::image::RGBAfColor>(_sequence[i], _resizeRatio))
            {
                // Either grow currently open region or create a new region
                if (regionOpen)
                {
                    region.second = frame;
                }
                else
                {
                    region.first = frame;
                    region.second = frame;
                    regionOpen = true;
                }
            }
            else
            {
                // Close currently open region
                if (regionOpen)
                {
                    intervals.append(QPoint(region.first, region.second));
                    regionOpen = false;
                }
            }
        }
    }

    // Last region may still be open
    if (regionOpen)
    {
        intervals.append(QPoint(region.first, region.second));
    }

    return intervals;
}

bool AsyncFetcher::getFrame(const std::string& path,
                            std::shared_ptr<image::Image<image::RGBAfColor>>& image,
                            oiio::ParamValueList& metadatas,
                            size_t& originalWidth,
                            size_t& originalHeight,
                            bool& missingFile,
                            bool& loadingError)
{
    // Need a cache
    if (!_cache)
    {
        return false;
    }

    // Upgrade the thread with the current Index
    auto it = _pathToSeqId.find(path);
    const bool inSequence = (it != _pathToSeqId.end());
    if (inSequence)
    {
        _currentIndex = static_cast<int>(it->second);
    }

    // Do we only lookup in the cache or do we allow to load on disk immediately.
    // The worker only walks the sequence: a path outside of it would never be fetched,
    // so it is loaded synchronously, even in asynchronous mode.
    const bool onlyCache = _isAsynchronous && inSequence;

    // Try to find in the cache
    std::optional<CacheValue> ovalue = _cache->get<aliceVision::image::RGBAfColor>(path, _currentIndex, _resizeRatio, onlyCache);

    if (ovalue.has_value())
    {
        auto& value = ovalue.value();
        image = value.get<aliceVision::image::RGBAfColor>();

        oiio::ParamValueList copy_metadatas = value.getMetadatas();
        metadatas = copy_metadatas;
        originalWidth = value.getOriginalWidth();
        originalHeight = value.getOriginalHeight();
        missingFile = value.isFileMissing();
        loadingError = value.hadErrorOnLoad();

        if (image)
        {
            _cache->setReferenceFrameId(_currentIndex);
        }

        return true;
    }
    else
    {
        // Wake the fetch thread only if not already signaled, to prevent
        // semaphore accumulation from rapid consecutive cache misses.
        if (_semLoop.available() == 0)
        {
            _semLoop.release(1);
        }
    }

    return false;
}

}  // namespace imgserve
}  // namespace qtAliceVision

#include <AsyncFetcher.moc>
