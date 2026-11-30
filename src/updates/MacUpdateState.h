// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>

namespace openpaint::macupdate {
class Descriptor {
  public:
    Descriptor() = default;
    explicit Descriptor(int fd) : fd_(fd) {}
    ~Descriptor();
    Descriptor(Descriptor&& other) noexcept;
    Descriptor& operator=(Descriptor&& other) noexcept;
    Descriptor(const Descriptor&) = delete;
    Descriptor& operator=(const Descriptor&) = delete;
    int get() const {
        return fd_;
    }
    explicit operator bool() const {
        return fd_ >= 0;
    }
    void reset();

  private:
    int fd_ = -1;
};
struct Session {
    std::string application, state, health, activation;
    Descriptor lease;
    bool unconfirmed = false;
    bool activatedHere = false;
};
bool stableVersion(const std::string& value);
bool validSlot(const std::string& value);
std::string executableBundle();
bool stagedBundle(const std::string& application);
std::string stateDirectory(const std::string& application);
std::string bundleVersion(const std::string& application);
bool privatePath(const std::string& path, bool directory);
bool eligible(const std::string& application);
bool verifyBundle(const std::string& application);
Descriptor stateLock(const std::string& application, bool create = true);
Descriptor runtimeLease(const std::string& application);
std::string readValue(const std::string& path);
bool atomicText(const std::string& path, const std::string& value);
bool prepare(const std::string& application, Session& session);
bool acknowledge(const std::string& application, const std::string& health);
bool healthy(const Session& session);
void cleanup(const std::string& application);
} // namespace openpaint::macupdate
