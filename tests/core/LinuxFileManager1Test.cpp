#include "LinuxFileManager1Protocol.h"

#include <QDebug>
#include <QString>
#include <QStringList>

namespace {

int fail(const QString &message)
{
    qCritical().noquote() << message;
    return 1;
}

} // namespace

int main()
{
    using namespace LinuxFileManager1Protocol;

    if (localPathFromUriOrPath(QStringLiteral("file:///tmp/hello%20world/file.txt"))
            != QLatin1String("/tmp/hello world/file.txt")
        || localPathFromUriOrPath(QStringLiteral("subdir/item"), QStringLiteral("/home/user"))
               != QLatin1String("/home/user/subdir/item")
        || !localPathFromUriOrPath(QStringLiteral("sftp://host/file")).isEmpty()
        || !localPathFromUriOrPath(QStringLiteral("mega://drive/folder")).isEmpty()
        || !localPathFromUriOrPath(QStringLiteral("   ")).isEmpty()) {
        return fail(QStringLiteral("localPathFromUriOrPath failed"));
    }

    const QStringList args{
        QStringLiteral("/usr/local/bin/fm"),
        QStringLiteral("--navigation-benchmark"),
        QStringLiteral("file:///tmp/dir%20one"),
        QStringLiteral("rel/sub"),
        QStringLiteral("file:///tmp/dir%20one"),
        QStringLiteral("--"),
        QStringLiteral("-literal-name"),
    };
    const QStringList expectedCli{
        QStringLiteral("/tmp/dir one"),
        QStringLiteral("/work/rel/sub"),
        QStringLiteral("/work/-literal-name"),
    };
    if (extractCliTargetPaths(args, QStringLiteral("/work")) != expectedCli) {
        return fail(QStringLiteral("extractCliTargetPaths failed"));
    }

    const QStringList uris{
        QStringLiteral("file:///tmp/a"),
        QStringLiteral("sftp://ignored/path"),
        QStringLiteral("file:///tmp/b"),
        QStringLiteral("file:///tmp/a"),
    };
    const QStringList expectedUris{
        QStringLiteral("/tmp/a"),
        QStringLiteral("/tmp/b"),
    };
    if (localPathsFromUris(uris) != expectedUris) {
        return fail(QStringLiteral("localPathsFromUris failed"));
    }

    return 0;
}
