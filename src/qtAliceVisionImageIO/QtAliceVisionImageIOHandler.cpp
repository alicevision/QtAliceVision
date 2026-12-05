#include "QtAliceVisionImageIOHandler.hpp"

#include <QDataStream>
#include <QDebug>
#include <QFileDevice>
#include <QFileInfo>
#include <QIODevice>
#include <QImage>
#include <QImageReader>
#include <QVariant>

#include <OpenImageIO/imagebuf.h>
#include <OpenImageIO/imagebufalgo.h>
#include <OpenImageIO/imageio.h>

#include <aliceVision/image/Image.hpp>
#include <aliceVision/image/io.hpp>
#include <aliceVision/image/pixelTypes.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <limits>
#include <memory>
#include <string>

namespace {

/**
 * @brief Compute the size at which an image is displayed once its pixel aspect ratio is applied.
 * @param[in] width Stored image width, in pixels.
 * @param[in] height Stored image height, in pixels.
 * @param[in] pixelAspectRatio Ratio between the displayed width and the stored width of a pixel.
 * @return The stored size with the width stretched by @p pixelAspectRatio, or an invalid QSize if
 *         @p width or @p height is not positive.
 * @note The pixel aspect ratio comes from untrusted file metadata. A non-finite or non-positive value is
 *       ignored, and other values are clamped to [minPixelAspectRatio, maxPixelAspectRatio]. The displayed
 *       width is at least 1 pixel and at most INT_MAX, so the conversion to int cannot overflow.
 *       Both option(Size) and read() use this function so that the announced size matches the returned image.
 */
QSize displaySize(int width, int height, float pixelAspectRatio)
{
    constexpr double minPixelAspectRatio = 0.1;
    constexpr double maxPixelAspectRatio = 10.0;

    if (width <= 0 || height <= 0)
    {
        return QSize();
    }

    if (!std::isfinite(pixelAspectRatio) || pixelAspectRatio <= 0.0f || pixelAspectRatio == 1.0f)
    {
        return QSize(width, height);
    }

    const double ratio = std::clamp(static_cast<double>(pixelAspectRatio), minPixelAspectRatio, maxPixelAspectRatio);
    const double displayWidth = std::round(static_cast<double>(width) * ratio);
    const double maxWidth = static_cast<double>(std::numeric_limits<int>::max());
   
    return QSize(static_cast<int>(std::clamp(displayWidth, 1.0, maxWidth)), height);
}

/**
 * @brief Check that a QImage::Format_RGB32 image of the given size fits in Qt's image allocation limit.
 * @param[in] size Size of the image to allocate.
 * @return true if @p size is not empty and the image fits in QImageReader::allocationLimit(), or if the limit is disabled.
 * @note Applies the same rule as QImageIOHandler::allocateImage(), for images that Qt allocates itself,
 *       such as the result of QImage::scaled(), so that the check happens before the allocation.
 */
bool fitsAllocationLimit(const QSize& size)
{
    if (size.isEmpty())
    {
        return false;
    }

    const int limitMB = QImageReader::allocationLimit();
    if (limitMB <= 0)
    {
        return true;
    }

    /** @note Format_RGB32 uses 4 bytes per pixel, and its 32-bit aligned rows have no padding. */
    const qint64 bytesPerLine = static_cast<qint64>(size.width()) * 4;
    const qint64 limitBytes = static_cast<qint64>(limitMB) << 20;
    
    return static_cast<qint64>(size.height()) <= limitBytes / bytesPerLine;
}

/**
 * @brief Check that the images read() allocates fit in Qt's image allocation limit, and log the reason otherwise.
 * @param[in] sourceSize Size of the decoded image.
 * @param[in] targetSize Size of the output image.
 * @return true if both sizes are not empty and fit in QImageReader::allocationLimit(), false otherwise.
 */
bool checkReadSizes(const QSize& sourceSize, const QSize& targetSize)
{
    for (const QSize& size : {sourceSize, targetSize})
    {
        if (size.isEmpty())
        {
            qWarning() << "[QtAliceVisionImageIO] Read image failed: empty image size" << size << ".";
            return false;
        }
        if (!fitsAllocationLimit(size))
        {
            qWarning() << "[QtAliceVisionImageIO] Read image failed: a" << size << "image exceeds the allocation limit of"
                       << QImageReader::allocationLimit() << "MB.";
            return false;
        }
    }
    return true;
}

/**
 * @brief List the file extensions OpenImageIO associates with a format.
 * @param[in] formatName OpenImageIO format name, as returned by ImageInput::format_name() (e.g. "openexr").
 * @return The lower-case extensions of @p formatName without the leading dot (e.g. "exr", "sxr", "mxr"),
 *         in OpenImageIO order, or an empty list if the format is unknown.
 * @note Parses the global "extension_list" attribute, formatted as "format:ext,ext;format:ext,...".
 */
QStringList extensionsOfFormat(const std::string& formatName)
{
    const QString extensionList = QString::fromStdString(oiio::get_string_attribute("extension_list"));
    const QString name = QString::fromStdString(formatName);
    for (const QString& entry : extensionList.split(';', Qt::SkipEmptyParts))
    {
        const qsizetype separator = entry.indexOf(':');
        if (separator < 0 || entry.left(separator).compare(name, Qt::CaseInsensitive) != 0)
        {
            continue;
        }
        QStringList extensions = entry.mid(separator + 1).toLower().split(',', Qt::SkipEmptyParts);
        for (QString& extension : extensions)
        {
            extension = extension.trimmed();
        }
        return extensions;
    }
    return QStringList();
}

}  // namespace

QtAliceVisionImageIOHandler::QtAliceVisionImageIOHandler(const QStringList& supportedFormats)
  : _supportedFormats(supportedFormats)
{
    qDebug() << "[QtAliceVisionImageIO] QtAliceVisionImageIOHandler";
}

QtAliceVisionImageIOHandler::~QtAliceVisionImageIOHandler() {}

bool QtAliceVisionImageIOHandler::canRead() const
{
    /**
     * @note QImageReader::format() returns the handler format after canRead(): it must stay a format key
     *       Qt routes to this plugin, so that the caller can read the file again with that format.
     *       An explicit format is kept; without one, name the format identified from the content.
     */
    if (!format().isEmpty())
    {
        return canRead(device());
    }

    const QByteArray detectedFormat = formatFromContent(device(), _supportedFormats);
    if (detectedFormat.isEmpty())
    {
        return false;
    }
    setFormat(detectedFormat);
    return true;
}

std::string QtAliceVisionImageIOHandler::readablePath(QIODevice* device)
{
    QFileDevice* d = dynamic_cast<QFileDevice*>(device);
    if (!d)
    {
        return std::string();
    }

    const std::string path = d->fileName().toStdString();
    if (path.empty() || path[0] == ':')
    {
        return std::string();
    }

    /**
     * @note Qt expects the image data at the current device position. The file is read from its path, i.e.
     *       from its start, so a device positioned elsewhere would be read from different data than Qt asks for.
     */
    if (d->pos() != 0)
    {
        qDebug() << "[QtAliceVisionImageIO] Device not at the start of the file (position" << d->pos() << "):" << d->fileName();
        return std::string();
    }
    return path;
}

bool QtAliceVisionImageIOHandler::canRead(QIODevice* device)
{
    const std::string path = readablePath(device);
    if (path.empty())
    {
        qDebug() << "[QtAliceVisionImageIO] Cannot read: invalid device";
        return false;
    }

    /**
     * @note Qt calls this function through canRead(): OpenImageIO exceptions must not propagate into Qt,
     *       so report the file as unreadable instead.
     */
    try
    {
        auto input = oiio::ImageInput::create(path);
        if (!input)
        {
            /**
             * @note A failed create() leaves a global OpenImageIO error message, reported at exit if never
             *       retrieved: retrieve it.
             */
            const std::string error = oiio::geterror();
            qDebug() << "[QtAliceVisionImageIO] Cannot read: failed to create image input:" << error.c_str();
            return false;
        }

        if (!(input->valid_file(path)))
        {
            qDebug() << "[QtAliceVisionImageIO] Cannot read: invalid file";
            return false;
        }
    }
    catch (const std::exception& e)
    {
        qWarning() << "[QtAliceVisionImageIO] Cannot read:" << e.what();
        return false;
    }
    catch (...)
    {
        qWarning() << "[QtAliceVisionImageIO] Cannot read: unknown exception.";
        return false;
    }

    qDebug() << "[QtAliceVisionImageIO] Can read file: " << path.c_str();
    return true;
}

QByteArray QtAliceVisionImageIOHandler::formatFromContent(QIODevice* device, const QStringList& supportedFormats)
{
    const std::string path = readablePath(device);
    if (path.empty())
    {
        return QByteArray();
    }

    try
    {
        auto input = oiio::ImageInput::create(path);
        if (!input)
        {
            /**
             * @note A failed create() leaves a global OpenImageIO error message, reported at exit if never
             *       retrieved. Unrecognized content is an expected answer here: retrieve and discard it.
             */
            const std::string error = oiio::geterror();
            qDebug() << "[QtAliceVisionImageIO] No OpenImageIO reader for the content:" << error.c_str();
            return QByteArray();
        }
        if (!input->valid_file(path))
        {
            return QByteArray();
        }

        const QStringList extensions = extensionsOfFormat(input->format_name());
        const QString suffix = QFileInfo(QString::fromStdString(path)).suffix().toLower();
        if (extensions.contains(suffix) && supportedFormats.contains(suffix, Qt::CaseInsensitive))
        {
            return suffix.toLatin1();
        }
        for (const QString& extension : extensions)
        {
            if (supportedFormats.contains(extension, Qt::CaseInsensitive))
            {
                return extension.toLatin1();
            }
        }
        qDebug() << "[QtAliceVisionImageIO] Content format not supported:" << input->format_name();
    }
    catch (const std::exception& e)
    {
        qWarning() << "[QtAliceVisionImageIO] Failed to identify the image format:" << e.what();
    }
    catch (...)
    {
        qWarning() << "[QtAliceVisionImageIO] Failed to identify the image format with unknown exception.";
    }
    return QByteArray();
}

std::string QtAliceVisionImageIOHandler::pathOfReadImage() const
{
    if (_readPath.empty() || device() != _readDevice)
    {
        return std::string();
    }
    QFileDevice* d = dynamic_cast<QFileDevice*>(device());
    if (!d || d->fileName().toStdString() != _readPath || d->pos() != d->size())
    {
        return std::string();
    }
    return _readPath;
}

bool QtAliceVisionImageIOHandler::read(QImage* image)
{
    /**
     * @note Forget the previous image first, so that option() never answers for it after a failed read().
     */
    _readPath.clear();
    _readDevice = nullptr;

    /**
     * @note Check the output pointer before decoding, instead of decoding the whole image and then
     *       dereferencing a null pointer.
     */
    if (!image)
    {
        qWarning() << "[QtAliceVisionImageIO] Read image failed: null output image.";
        return false;
    }

    const std::string path = readablePath(device());
    if (path.empty())
    {
        qWarning() << "[QtAliceVisionImageIO] Read image failed: the device is not a file positioned at its start.";
        return false;
    }

    qDebug() << "[QtAliceVisionImageIO] Read image: " << path.c_str();
    aliceVision::image::Image<aliceVision::image::RGBColor> img;

    try
    {
        const oiio::ImageSpec inSpec = aliceVision::image::readImageSpec(path);
        const float pixelAspectRatio = inSpec.get_float_attribute("PixelAspectRatio", 1.0f);

        /**
         * @note Qt expects the ScaledSize option to give the exact output size: the caller (QImageReader,
         *       QML Image sourceSize) already computed it from the Size option, aspect ratio included.
         *       Otherwise the output is the display size, with the pixel aspect ratio applied.
         *       Both cases ignore the aspect ratio of the stored pixels, so a single resampling reaches the
         *       target size: stretching to the display size first would only resample twice and allocate a
         *       full-resolution intermediate image.
         */
        if (_scaledSize.isValid())
        {
            qDebug() << "[QtAliceVisionImageIO] _scaledSize: " << _scaledSize.width() << "x" << _scaledSize.height();
        }
        const auto outputSize = [this, pixelAspectRatio](int imageWidth, int imageHeight) {
            return _scaledSize.isValid() ? _scaledSize : displaySize(imageWidth, imageHeight, pixelAspectRatio);
        };

        /**
         * @note The decoded and output images must respect Qt's allocation limit (QImageReader::setAllocationLimit()):
         *       an exact ScaledSize or a pixel aspect ratio can make the output larger than the decoded image.
         *       Check them from the spec first, so that an oversized image is rejected before readImage() allocates
         *       and decodes its pixels: readImageSpec() opens the file with the same orientation configuration as
         *       readImage() (raw:user_flip disabled), and the other decoding options do not change the dimensions.
         */
        if (!checkReadSizes(QSize(inSpec.width, inSpec.height), outputSize(inSpec.width, inSpec.height)))
        {
            return false;
        }

        aliceVision::image::readImage(path, img, aliceVision::image::EImageColorSpace::SRGB);

        oiio::ImageBuf inBuf;
        aliceVision::image::getBufferFromImage(img, inBuf);

        /**
         * @note The output buffers are sized from the decoded pixels, which they must fit, and their sizes are
         *       checked again: the spec dimensions are only expected to match them.
         */
        const int width = img.width();
        const int height = img.height();

        qDebug() << "[QtAliceVisionImageIO] width:" << width << ", height:" << height << ", nchannels:" << inSpec.nchannels
                 << ", pixelAspectRatio:" << pixelAspectRatio;

        const QSize targetSize = outputSize(width, height);
        if (!checkReadSizes(QSize(width, height), targetSize))
        {
            return false;
        }

        qDebug() << "[QtAliceVisionImageIO] create output QImage";
        /**
         * @note QImageIOHandler::allocateImage() enforces Qt's allocation limit, and fails for invalid dimensions
         *       or when memory is insufficient (very large images). bits() would then be null and get_pixels()
         *       would write through it.
         */
        QImage result;
        if (!QImageIOHandler::allocateImage(QSize(width, height), QImage::Format_RGB32, &result))
        {
            qWarning() << "[QtAliceVisionImageIO] Read image failed: cannot allocate a" << width << "x" << height << "image.";
            return false;
        }

        qDebug() << "[QtAliceVisionImageIO] shuffle channels";
        const int nchannels = 4;
        const oiio::TypeDesc typeDesc = oiio::TypeDesc::UINT8;
        oiio::ImageSpec requestedSpec(width, height, nchannels, typeDesc);
        oiio::ImageBuf tmpBuf(requestedSpec);
        int channelOrder[] = {2, 1, 0, -1};
        float channelValues[] = {1.f, 1.f, 1.f, 1.f};
        if (!oiio::ImageBufAlgo::channels(tmpBuf, inBuf, 4, channelOrder, channelValues, {}, false))
        {
            qWarning() << "[QtAliceVisionImageIO] Read image failed: channel shuffle error:" << tmpBuf.geterror().c_str();
            return false;
        }
        inBuf.swap(tmpBuf);

        /**
         * @warning get_pixels() writes the whole ROI into result.bits(): the ROI must match the QImage dimensions.
         */
        oiio::ROI exportROI = inBuf.roi();
        if (exportROI.width() != width || exportROI.height() != height)
        {
            qWarning() << "[QtAliceVisionImageIO] Read image failed: unexpected buffer size" << exportROI.width() << "x" << exportROI.height()
                       << ", expected" << width << "x" << height << ".";
            return false;
        }

        qDebug() << "[QtAliceVisionImageIO] fill output QImage";
        exportROI.chbegin = 0;
        exportROI.chend = nchannels;
        if (!inBuf.get_pixels(exportROI, typeDesc, result.bits()))
        {
            qWarning() << "[QtAliceVisionImageIO] Read image failed: cannot export pixels:" << inBuf.geterror().c_str();
            return false;
        }

        if (targetSize != result.size())
        {
            QImage scaled = result.scaled(targetSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            if (scaled.isNull())
            {
                qWarning() << "[QtAliceVisionImageIO] Read image failed: cannot scale the image to" << targetSize << ".";
                return false;
            }
            result = scaled;
        }

        *image = result;

        /**
         * @note Qt expects a handler to leave the device after the image data it read. The file holds a single
         *       image read from its path, so move the device to its end. option() then answers from _readPath,
         *       as QImageReader queries options of the image after read() (e.g. ImageTransformation).
         */
        _readPath = path;
        _readDevice = device();
        if (!device()->seek(device()->size()))
        {
            qWarning() << "[QtAliceVisionImageIO] Cannot move the device after the image data.";
        }
        return true;
    }
    catch (const std::exception& e)
    {
        qWarning() << "[QtAliceVisionImageIO] Read image failed:" << e.what();
    }
    catch (...)
    {
        qWarning() << "[QtAliceVisionImageIO] Read image failed with unknown exception.";
    }

    return false;
}

bool QtAliceVisionImageIOHandler::write(const QImage&)
{
    return false;
}

bool QtAliceVisionImageIOHandler::supportsOption(ImageOption option) const
{
    if (option == Size)
        return true;
    if (option == ImageTransformation)
        return true;
    if (option == ScaledSize)
        return true;

    return false;
}

QVariant QtAliceVisionImageIOHandler::option(ImageOption option) const
{
    if (option == ScaledSize)
    {
        return _scaledSize;
    }

    /**
     * @note Only Size and ImageTransformation come from the file metadata: answer other options
     *       without opening the file.
     */
    if (option != Size && option != ImageTransformation)
    {
        return QImageIOHandler::option(option);
    }

    /**
     * @note After read(), the device is at the end of the file: answer for the image read, from its path.
     */
    std::string path = readablePath(device());
    if (path.empty())
    {
        path = pathOfReadImage();
    }
    if (path.empty())
    {
        qDebug("[QtAliceVisionImageIO] Read image options failed: the device is not a file positioned at its start.");
        return QImageIOHandler::option(option);
    }

    /**
     * @note readImageSpec() throws when the file cannot be opened (deleted, unreadable or corrupted file).
     *       Exceptions must not propagate through Qt, so fall back to the default handler behavior.
     */
    oiio::ImageSpec spec;
    try
    {
        spec = aliceVision::image::readImageSpec(path);
    }
    catch (const std::exception& e)
    {
        qWarning() << "[QtAliceVisionImageIO] Failed to read image spec:" << e.what();
        return QImageIOHandler::option(option);
    }
    catch (...)
    {
        qWarning() << "[QtAliceVisionImageIO] Failed to read image spec with unknown exception.";
        return QImageIOHandler::option(option);
    }

    if (option == Size)
    {
        /**
         * @note read() stretches the image by its pixel aspect ratio, so the announced size must include it.
         */
        return displaySize(spec.width, spec.height, spec.get_float_attribute("PixelAspectRatio", 1.0f));
    }
    else if (option == ImageTransformation)
    {
        int orientation = 0;
        spec.getattribute("orientation", oiio::TypeInt, &orientation);
        switch (orientation)
        {
            case 1:
                return QImageIOHandler::TransformationNone;
                break;
            case 2:
                return QImageIOHandler::TransformationMirror;
                break;
            case 3:
                return QImageIOHandler::TransformationRotate180;
                break;
            case 4:
                return QImageIOHandler::TransformationFlip;
                break;
            case 5:
                return QImageIOHandler::TransformationFlipAndRotate90;
                break;
            case 6:
                return QImageIOHandler::TransformationRotate90;
                break;
            case 7:
                return QImageIOHandler::TransformationMirrorAndRotate90;
                break;
            case 8:
                return QImageIOHandler::TransformationRotate270;
                break;
            default:
                break;
        }
    }
    return QImageIOHandler::option(option);
}

void QtAliceVisionImageIOHandler::setOption(ImageOption option, const QVariant& value)
{
    if (option == ScaledSize && value.isValid())
    {
        _scaledSize = value.value<QSize>();
        qDebug() << "[QtAliceVisionImageIO] setOption scaledSize: " << _scaledSize.width() << "x" << _scaledSize.height();
    }
}

QByteArray QtAliceVisionImageIOHandler::name() const { return "AliceVisionImageIO"; }
