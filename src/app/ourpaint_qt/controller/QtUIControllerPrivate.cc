#include "QtUIControllerPrivate.h"

#include <QByteArray>

#include <string>

namespace QtApp::Private {
QString pathToQString(const std::filesystem::path& path) {
    const auto utf8Path = path.u8string();
    return QString::fromUtf8(reinterpret_cast<const char*>(utf8Path.data()),
                             qsizetype(utf8Path.size()));
}

std::filesystem::path pathFromQString(const QString& path) {
    const QByteArray utf8Path = path.toUtf8();
    const auto* const begin = reinterpret_cast<const char8_t*>(utf8Path.constData());
    return std::filesystem::path(std::u8string(begin, begin + utf8Path.size()));
}

}  // namespace QtApp::Private
