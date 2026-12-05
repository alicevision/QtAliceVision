#pragma once

#include <QByteArray>
#include <QImage>
#include <QImageIOHandler>
#include <QStringList>

#include <string>

class QtAliceVisionImageIOHandler : public QImageIOHandler
{
  public:
    /**
     * @brief Build a handler with no device and no scaled size.
     * @param[in] supportedFormats lower-case format keys the plugin handles (e.g. "exr"),
     *            used by canRead() to name a format identified from the content.
     */
    explicit QtAliceVisionImageIOHandler(const QStringList& supportedFormats = QStringList());
    ~QtAliceVisionImageIOHandler();

    bool canRead() const override;
    bool read(QImage* image) override;
    bool write(const QImage& image) override;

    QByteArray name() const;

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

    QVariant option(ImageOption option) const override;
    void setOption(ImageOption option, const QVariant& value) override;
    bool supportsOption(ImageOption option) const override;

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
