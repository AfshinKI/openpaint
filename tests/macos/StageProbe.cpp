// SPDX-License-Identifier: GPL-3.0-or-later
#include "updates/MacUpdate.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <iostream>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const auto arguments = app.arguments();
    if (arguments.size() != 4 && arguments.size() != 5)
        return 2;
    QFile file(arguments[1]);
    if (!file.open(QIODevice::ReadOnly))
        return 3;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file))
        return 4;
    PortableAsset asset{arguments[2], QUrl("https://github.com/generated-test.zip"), hash.result(),
                        file.size()};
    auto cancelled = std::make_shared<std::atomic_bool>(false);
    if (arguments.value(4) == "cancel")
        cancelled->store(true);
    if (arguments.value(4) == "bad-hash")
        asset.sha256.fill('\0');
    const auto result = MacUpdate::stage(arguments[1], asset, arguments[3], cancelled);
    if (!result.ready)
        std::cerr << result.error.toStdString() << '\n';
    return result.ready ? 0 : 1;
}
