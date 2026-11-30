// SPDX-License-Identifier: GPL-3.0-or-later
// Generated native fixture only; never opens artwork or contacts a network.
#include "updates/MacUpdateState.h"
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <unistd.h>

namespace native = openpaint::macupdate;
int main(int argc, char** argv) {
    if (argc == 3 && std::string(argv[1]) == "--prepare-only") {
        native::Session session;
        return native::prepare(argv[2], session) ? 0 : 91;
    }
    const auto root = native::executableBundle();
    if (root.empty() || native::stagedBundle(root))
        return 92;
    auto lease = native::runtimeLease(root);
    if (native::eligible(root) && !lease)
        return 93;
    std::ifstream input(root + "/Contents/Resources/mode.txt");
    std::string mode;
    input >> mode;
    if (mode == "fail")
        return 23;
    if (mode == "bootstrap-fail" && std::filesystem::path(argv[0]).filename() == "OpenPaint")
        return 24;
    if (argc > 1 && std::string(argv[1]) == "--version") {
        std::cout << "OpenPaint " << native::bundleVersion(root) << '\n';
        return 0;
    }
    const auto state = native::stateDirectory(root);
    if (const char* health = std::getenv("OPENPAINT_MAC_HEALTH")) {
        bool ready = false;
        for (int i = 0; i < 200 && !ready; ++i) {
            ready = native::acknowledge(root, health);
            if (!ready)
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        if (!ready)
            return 94;
    }
    std::ofstream log(state + "/probe-events.txt", std::ios::app);
    log << "launch " << getpid() << '\n';
    for (int i = 1; i < argc; ++i) {
        std::cout << "arg=" << argv[i] << '\n';
        log << "arg=" << argv[i] << '\n';
    }
    log.flush();
    if (mode == "hold") {
        for (int i = 0; i < 1000; ++i) {
            if (access((state + "/release").c_str(), F_OK) == 0)
                return 0;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        return 95;
    }
    return 0;
}
