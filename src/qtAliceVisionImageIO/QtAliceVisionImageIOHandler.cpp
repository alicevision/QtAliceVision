#include "QtAliceVisionImageIOHandler.hpp"

#include <QDataStream>
#include <QDebug>
#include <QFileDevice>
#include <QIODevice>
#include <QImage>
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
    /** @brief Smallest pixel aspect ratio applied; smaller values from the metadata are clamped to it. */
    constexpr double minPixelAspectRatio = 0.1;
    /** @brief Largest pixel aspect ratio applied; larger values from the metadata are clamped to it. */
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

}  // namespace

QtAliceVisionImageIOHandler::QtAliceVisionImageIOHandler() { qDebug() << "[QtAliceVisionImageIO] QtAliceVisionImageIOHandler"; }

QtAliceVisionImageIOHandler::~QtAliceVisionImageIOHandler() {}

bool QtAliceVisionImageIOHandler::canRead() const
{
    if (canRead(device()))
    {
        setFormat(name());
        return true;
    }
    return false;
}

bool QtAliceVisionImageIOHandler::canRead(QIODevice* device)
{
    QFileDevice* d = dynamic_cast<QFileDevice*>(device);
    if (!d)
    {
        qDebug() << "[QtAliceVisionImageIO] Cannot read: invalid device";
        return false;
    }

    const std::string path = d->fileName().toStdString();
    auto input = oiio::ImageInput::create(path);
    if (!input)
    {
        qDebug() << "[QtAliceVisionImageIO] Cannot read: failed to create image input";
        return false;
    }

    if (!(input->valid_file(path)))
    {
        qDebug() << "[QtAliceVisionImageIO] Cannot read: invalid file";
        return false;
    }

    qDebug() << "[QtAliceVisionImageIO] Can read file: " << d->fileName();
    return true;
}

bool QtAliceVisionImageIOHandler::read(QImage* image)
{
    /**
     * @note Check the output pointer before decoding, instead of decoding the whole image and then
     *       dereferencing a null pointer.
     */
    if (!image)
    {
        qWarning() << "[QtAliceVisionImageIO] Read image failed: null output image.";
        return false;
    }

    QFileDevice* d = dynamic_cast<QFileDevice*>(device());
    if (!d)
    {
        qWarning() << "[QtAliceVisionImageIO] Read image failed (not a FileDevice).";
        return false;
    }
    const std::string path = d->fileName().toStdString();

    qDebug() << "[QtAliceVisionImageIO] Read image: " << path.c_str();
    aliceVision::image::Image<aliceVision::image::RGBColor> img;

    try
    {
        aliceVision::image::readImage(path, img, aliceVision::image::EImageColorSpace::SRGB);

        oiio::ImageBuf inBuf;
        aliceVision::image::getBufferFromImage(img, inBuf);

        /**
         * @note The spec is only used for metadata. Image dimensions are taken from the decoded pixels:
         *       readImage() and readImageSpec() open the file with different configurations, so their
         *       dimensions are not guaranteed to match, and the output buffers must fit the decoded pixels.
         */
        const oiio::ImageSpec inSpec = aliceVision::image::readImageSpec(path);
        const float pixelAspectRatio = inSpec.get_float_attribute("PixelAspectRatio", 1.0f);
        const int width = img.width();
        const int height = img.height();

        qDebug() << "[QtAliceVisionImageIO] width:" << width << ", height:" << height << ", nchannels:" << inSpec.nchannels
                 << ", pixelAspectRatio:" << pixelAspectRatio;

        qDebug() << "[QtAliceVisionImageIO] create output QImage";
        QImage result(width, height, QImage::Format_RGB32);
        /**
         * @note QImage allocation fails for invalid dimensions or when memory is insufficient (very large images).
         *       bits() would then be null and get_pixels() would write through it.
         */
        if (result.isNull())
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

        const QSize outputSize = displaySize(width, height, pixelAspectRatio);
        if (outputSize != result.size())
        {
            result = result.scaled(outputSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }

        if (_scaledSize.isValid())
        {
            qDebug() << "[QtAliceVisionImageIO] _scaledSize: " << _scaledSize.width() << "x" << _scaledSize.height();
            *image = result.scaled(_scaledSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        else
        {
            *image = result;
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

    QFileDevice* d = dynamic_cast<QFileDevice*>(device());
    if (!d)
    {
        qDebug("[QtAliceVisionImageIO] Read image failed (not a FileDevice).");
        return QImageIOHandler::option(option);
    }
    const std::string path = d->fileName().toStdString();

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
