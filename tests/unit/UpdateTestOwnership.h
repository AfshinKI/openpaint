// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QByteArray>
#include <QtGlobal>
#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#elif defined(Q_OS_UNIX)
#include <sys/stat.h>
#endif

// Elevated Windows runners may default new objects to Administrators ownership.
// Fixtures intentionally model a per-user install. Change only this test process's
// default owner for the fixture/worker lifetime and restore it afterward; production
// ownership checks must continue to require TokenUser.
class ScopedUpdateTestOwner {
  public:
    ScopedUpdateTestOwner() {
#ifdef Q_OS_WIN
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_ADJUST_DEFAULT, &token_))
            return;
        DWORD size = 0;
        GetTokenInformation(token_, TokenOwner, nullptr, 0, &size);
        previous_.resize(int(size));
        if (!GetTokenInformation(token_, TokenOwner, previous_.data(), size, &size))
            return;
        size = 0;
        GetTokenInformation(token_, TokenUser, nullptr, 0, &size);
        QByteArray user(int(size), '\0');
        if (!GetTokenInformation(token_, TokenUser, user.data(), size, &size))
            return;
        TOKEN_OWNER owner{reinterpret_cast<TOKEN_USER*>(user.data())->User.Sid};
        valid_ = SetTokenInformation(token_, TokenOwner, &owner, sizeof(owner));
#else
#ifdef Q_OS_UNIX
        previousMask_ = umask(0077);
#endif
        valid_ = true;
#endif
    }
    ~ScopedUpdateTestOwner() {
#ifdef Q_OS_WIN
        if (valid_) {
            const auto owner = *reinterpret_cast<const TOKEN_OWNER*>(previous_.constData());
            if (!SetTokenInformation(token_, TokenOwner, const_cast<TOKEN_OWNER*>(&owner),
                                     sizeof(owner)))
                qFatal("Could not restore the test process token owner");
        }
        if (token_)
            CloseHandle(token_);
#endif
#ifdef Q_OS_UNIX
        umask(previousMask_);
#endif
    }
    ScopedUpdateTestOwner(const ScopedUpdateTestOwner&) = delete;
    ScopedUpdateTestOwner& operator=(const ScopedUpdateTestOwner&) = delete;
    bool valid() const {
        return valid_;
    }

  private:
    bool valid_ = false;
#ifdef Q_OS_WIN
    HANDLE token_ = nullptr;
    QByteArray previous_;
#endif
#ifdef Q_OS_UNIX
    mode_t previousMask_ = 0;
#endif
};
