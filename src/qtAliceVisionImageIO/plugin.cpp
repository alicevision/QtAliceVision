#include "plugin.hpp"
#include "QtAliceVisionImageIOHandler.hpp"
#include "QtAliceVisionImageIOPluginKeys.hpp"

#include <QDebug>
#include <QFileDevice>

#include <aliceVision/image/io.hpp>

#include <iostream>
#include <string>

using namespace aliceVision;

QtAliceVisionImageIOPlugin::QtAliceVisionImageIOPlugin()
{
    qDebug("[QtAliceVisionImageIO] init supported extensions.");

    /**
     * @note Qt only routes to the plugin the formats listed in the keys of its metadata, so only those keys are
     *       supported: a format identified from the content must be a key Qt can route back to the plugin.
     */
    QStringList pluginKeys;
    for (const char* key : qtAliceVisionImageIOPluginKeys)
    {
        pluginKeys.append(QString::fromLatin1(key));
    }

    std::vector<std::string> extensions = image::getSupportedExtensions();
    for (auto& ext : extensions)
    {
        QString format = QString::fromStdString(ext).toLower();
        format.remove('.');
        if (!pluginKeys.contains(format) || _supportedExtensions.contains(format))
        {
            continue;
        }
        qDebug() << "[QtAliceVisionImageIO] supported format: " << format;
        _supportedExtensions.append(format);
    }
    qInfo() << "[QtAliceVisionImageIO] Plugin Initialized";
}

QtAliceVisionImageIOPlugin::~QtAliceVisionImageIOPlugin() {}

QImageIOPlugin::Capabilities QtAliceVisionImageIOPlugin::capabilities(QIODevice* device, const QByteArray& format) const
{
    /**
     * @note Qt calls this function without a device to query the formats the plugin supports
     *       (e.g. QImageReader::supportedImageFormats()): the answer then only depends on the format.
     *       With a device, only regular files are supported, as the handler reads the image from its path.
     */
    if (device)
    {
        QFileDevice* d = dynamic_cast<QFileDevice*>(device);
        if (!d)
        {
            return QImageIOPlugin::Capabilities();
        }

        const std::string path = d->fileName().toStdString();
        if (path.empty() || path[0] == ':')
        {
            return QImageIOPlugin::Capabilities();
        }
    }

#ifdef QT_ALICEVISIONIMAGEIO_USE_FORMATS_BLACKLIST
    /**
     * @brief Formats left to Qt's native plugins for performance, as format keys (file suffixes).
     */
    static const QStringList blacklist{"jpeg", "jpg", "png", "ico"};
#endif

    /**
     * @note Qt calls this function with an empty format to identify the format of a device from its content
     *       (e.g. QImageReader::setDecideFormatFromContent(), or a file without a known suffix).
     */
    if (format.isEmpty())
    {
        if (!device)
        {
            return QImageIOPlugin::Capabilities();
        }
        const QString detectedFormat = QString::fromLatin1(QtAliceVisionImageIOHandler::formatFromContent(device, _supportedExtensions));
        if (detectedFormat.isEmpty())
        {
            qDebug() << "[QtAliceVisionImageIO] Capabilities: content not recognized.";
            return QImageIOPlugin::Capabilities();
        }
#ifdef QT_ALICEVISIONIMAGEIO_USE_FORMATS_BLACKLIST
        if (blacklist.contains(detectedFormat, Qt::CaseSensitivity::CaseInsensitive))
        {
            return QImageIOPlugin::Capabilities();
        }
#endif
        qDebug() << "[QtAliceVisionImageIO] Capabilities: content recognized as \"" << detectedFormat << "\".";
        return Capabilities(CanRead);
    }

#ifdef QT_ALICEVISIONIMAGEIO_USE_FORMATS_BLACKLIST
    if (blacklist.contains(format, Qt::CaseSensitivity::CaseInsensitive))
    {
        return QImageIOPlugin::Capabilities();
    }
#endif

    if (_supportedExtensions.contains(format, Qt::CaseSensitivity::CaseInsensitive))
    {
        qDebug() << "[QtAliceVisionImageIO] Capabilities: extension \"" << QString(format) << "\" supported.";
        Capabilities capabilities(CanRead);
        return capabilities;
    }

    qDebug() << "[QtAliceVisionImageIO] Capabilities: extension \"" << QString(format) << "\" not supported";
    return QImageIOPlugin::Capabilities();
}

QImageIOHandler* QtAliceVisionImageIOPlugin::create(QIODevice* device, const QByteArray& format) const
{
    QtAliceVisionImageIOHandler* handler = new QtAliceVisionImageIOHandler(_supportedExtensions);
    handler->setDevice(device);
    handler->setFormat(format);
    return handler;
}
