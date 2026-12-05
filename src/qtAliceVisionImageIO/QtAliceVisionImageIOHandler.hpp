#pragma once

#include <QByteArray>
#include <QImage>
#include <QImageIOHandler>
#include <QStringList>

#include <string>

/**
 * @brief Qt image handler that reads one image file through AliceVision (OpenImageIO).
 *
 * Instances are created by QtAliceVisionImageIOPlugin::create() for each image Qt reads
 * (QImageReader, QImage::load, QML Image, ...), and used by that single reader.
 *
 * Contracts with Qt:
 * - Ownership: the handler is owned by its caller (typically QImageReader), which
 *   deletes it when done. The device set with setDevice() is not owned by the handler.
 * - Device: AliceVision reads images from a path, not from a stream. The device must be
 *   a QFileDevice on a file positioned at its start (see readablePath()): the handler
 *   only uses its file name and never reads from the device itself. Qt expects the
 *   image data at the current device position, which the path only gives faithfully
 *   when the device is at the start of the file: other devices are refused by every
 *   method, probes and read() alike. Probes leave the device position untouched, and a
 *   successful read() moves the device to its end, after the image data, as Qt's own
 *   handlers do.
 * - Call sequence: Qt may call canRead(), supportsOption(), option() and setOption()
 *   in any order, any number of times, then read(). The handler keeps no state between
 *   calls apart from the requested scaled size (_scaledSize) and the format.
 * - Exceptions: AliceVision and OpenImageIO may throw. Exceptions must never propagate
 *   into Qt, so read(), option(), canRead() and formatFromContent() catch them and
 *   report a failure instead.
 * - Threading: a handler is used by one thread at a time, but several handlers may run
 *   concurrently in different threads (e.g. asynchronous QML image loading).
 */
class QtAliceVisionImageIOHandler : public QImageIOHandler
{
  public:
    /**
     * @brief Build a handler with no device and no scaled size.
     *
     * The plugin then sets the device and format with setDevice() and setFormat().
     *
     * @param[in] supportedFormats lower-case format keys the plugin handles (e.g. "exr"),
     *            used by canRead() to name a format identified from the content.
     */
    explicit QtAliceVisionImageIOHandler(const QStringList& supportedFormats = QStringList());

    /**
     * @brief Destroy the handler. The device is not owned and is not closed.
     */
    ~QtAliceVisionImageIOHandler();

    /**
     * @brief Tell Qt whether the current device holds an image this handler can read.
     *
     * Reimplements QImageIOHandler::canRead(). Qt calls it before read() (e.g. through
     * QImageReader::canRead()) to check the content of the device.
     * As Qt requires, the device is left in its original state: only its file name is used.
     *
     * QImageReader::format() returns the handler format after calling canRead(), and the
     * caller may use it to read the file again with an explicit format. So:
     * - An explicit format (the file suffix, or the format the caller requested) is kept.
     * - Without a format (content detection), the format is set to the plugin format key
     *   identified from the content by formatFromContent(), e.g. "exr".
     *
     * @return true if the device is a file that OpenImageIO recognizes as a valid image
     *         and, without an explicit format, if its content matches a supported format.
     */
    bool canRead() const override;

    /**
     * @brief Decode the image and store it in @p image.
     *
     * Reimplements QImageIOHandler::read(). The returned image follows the options
     * Qt negotiated with the handler:
     * - Its pixels are converted to sRGB and stored as QImage::Format_RGB32.
     * - It is stretched horizontally by the pixel aspect ratio, so that its size matches
     *   the Size option reported by option().
     * - If the ScaledSize option was set with setOption(), it is resized to exactly that
     *   size, without keeping the aspect ratio: Qt computed that size itself from the
     *   Size option and expects it as is.
     * - The orientation stored in the file is not applied: it is reported through the
     *   ImageTransformation option, and Qt applies it after read() when automatic
     *   transformation is enabled (QImageReader::setAutoTransform()).
     * - Both the decoded image and the output image respect Qt's allocation limit
     *   (QImageReader::setAllocationLimit()), as an exact ScaledSize or a pixel aspect
     *   ratio can make the output larger than the decoded image. Their sizes are checked
     *   from the file metadata before decoding, so that an oversized image is rejected
     *   without being decoded, then again from the decoded pixels before any QImage is
     *   allocated.
     *
     * On success, the device is moved to its end, after the image data, as Qt expects;
     * it is left untouched on failure.
     *
     * @param[out] image the decoded image. Left unchanged on failure.
     * @return true on success, false if @p image is nullptr, the device is not a file,
     *         the file cannot be decoded, an image exceeds the allocation limit, or the
     *         output image cannot be allocated or scaled.
     */
    bool read(QImage* image) override;

    /**
     * @brief Writing is not supported.
     *
     * Reimplements QImageIOHandler::write(). Qt never calls it, as the plugin does not
     * report QImageIOPlugin::CanWrite.
     *
     * @param[in] image ignored.
     * @return always false.
     */
    bool write(const QImage& image) override;

    /**
     * @brief Name of this handler, used as the format set by canRead().
     * @return "AliceVisionImageIO".
     */
    QByteArray name() const;

    /**
     * @brief Check whether @p device holds an image OpenImageIO can read.
     *
     * Opens the file named by the device to validate it. Does not read from the device.
     *
     * @param[in] device the device to check, may be nullptr.
     * @return true if readablePath() accepts @p device and its file is recognized as a
     *         valid image by OpenImageIO, false otherwise.
     */
    static bool canRead(QIODevice* device);

    /**
     * @brief Path of the file to read for @p device, if the handler can read it faithfully.
     *
     * The handler reads images from a file path, while Qt expects the image data at the
     * current device position: the path only matches that data when the device is a file
     * positioned at its start. Every method that turns a device into a path goes through
     * this function.
     *
     * @param[in] device the device to check, may be nullptr.
     * @return the file name if @p device is a QFileDevice on a file, other than a Qt
     *         resource (path starting with ':'), positioned at its start. Empty otherwise.
     */
    static std::string readablePath(QIODevice* device);

    /**
     * @brief Identify the format of the image held by @p device from its content.
     *
     * Opens the file named by the device with OpenImageIO, which tries the reader matching
     * the file extension, then every known reader. Does not read from the device, so its
     * state is left untouched as Qt requires for content detection.
     *
     * @param[in] device the device to check, may be nullptr.
     * @param[in] supportedFormats lower-case format keys the plugin handles.
     * @return the key of @p supportedFormats matching the detected format: the file suffix
     *         if it is one of the detected format's extensions, otherwise the first of its
     *         extensions found in @p supportedFormats (e.g. "exr" for an OpenEXR file).
     *         Empty if the device is not a file, the content is not a valid image, or its
     *         format is not supported.
     */
    static QByteArray formatFromContent(QIODevice* device, const QStringList& supportedFormats);

    /**
     * @brief Return the value of an image option, read from the file metadata.
     *
     * Reimplements QImageIOHandler::option(). Qt queries options before read(), e.g.
     * QImageReader::size() for the Size option, or QML Image to compute the ScaledSize
     * it will request, and after read(), e.g. ImageTransformation for automatic
     * transformation: once read() moved the device to its end, options are read from
     * the file of the image read, as long as the device is still where read() left it
     * (pathOfReadImage()). Supported options:
     * - Size: the size of the image returned by read() without ScaledSize, i.e. the
     *   stored size stretched by the pixel aspect ratio.
     * - ImageTransformation: the transformation matching the EXIF orientation of the
     *   file, for Qt to apply after read().
     * - ScaledSize: the size set with setOption() (_scaledSize), invalid if none was set.
     *
     * Only Size and ImageTransformation open the file to read its metadata.
     *
     * @param[in] option the option to query.
     * @return the option value, or the default QImageIOHandler::option() value (an
     *         invalid QVariant) for unsupported options, unknown orientations, or when
     *         the device is not a file or its metadata cannot be read.
     */
    QVariant option(ImageOption option) const override;

    /**
     * @brief Set an option requested by Qt for the next read().
     *
     * Reimplements QImageIOHandler::setOption(). Only ScaledSize is used: it is stored
     * in _scaledSize. Other options are ignored.
     *
     * @param[in] option the option to set.
     * @param[in] value the option value; ignored if invalid.
     */
    void setOption(ImageOption option, const QVariant& value) override;

    /**
     * @brief Tell Qt which options this handler supports.
     *
     * Reimplements QImageIOHandler::supportsOption(). Qt only calls option() and
     * setOption() for supported options; in particular, QImageReader only forwards its
     * scaled size to the handler when ScaledSize is supported, and scales the image
     * itself otherwise.
     *
     * @param[in] option the option to check.
     * @return true for Size, ImageTransformation and ScaledSize, false otherwise.
     */
    bool supportsOption(ImageOption option) const override;

    /**
     * @brief Exact output size requested by Qt through the ScaledSize option.
     *
     * Invalid (the default) when no scaled size was requested: read() then returns the
     * image at the size reported by the Size option.
     */
    QSize _scaledSize;

  private:
    /**
     * @brief Lower-case format keys the plugin handles, given at construction.
     */
    QStringList _supportedFormats;

    /**
     * @brief Path of the image read by the last successful read(), empty before.
     *
     * read() moves the device to its end, after the image data, so readablePath() refuses
     * it afterwards: option() uses this path, through pathOfReadImage(), to answer for the
     * image read. Cleared at the start of each read().
     */
    std::string _readPath;

    /**
     * @brief Device of the image read by the last successful read(), nullptr before.
     *
     * Only compared with device(), never dereferenced: it identifies the device read, as
     * QImageIOHandler::setDevice() is not virtual and cannot reset _readPath.
     */
    QIODevice* _readDevice = nullptr;

    /**
     * @brief Path of the image read by the last successful read(), if the device is still
     *        where read() left it.
     *
     * @return _readPath if device() is the device read (_readDevice), on the same file,
     *         and still at its end, as read() left it. Empty otherwise: no image was read,
     *         the last read() failed, or the device was changed or moved since.
     */
    std::string pathOfReadImage() const;
};
