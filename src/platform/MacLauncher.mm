// SPDX-License-Identifier: GPL-3.0-or-later
// Native AppKit bootstrapper: Qt is loaded only by the selected editor child.
#include "updates/MacUpdateState.h"
#import <AppKit/AppKit.h>
#include <cerrno>
#include <cstdio>
#include <spawn.h>
#include <string_view>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

extern char** environ;
namespace native = openpaint::macupdate;
namespace {
native::Session session;
std::vector<std::string> originalArguments;
std::vector<pid_t> children;
int exitCode = 0;
bool commandOnly = false;
bool launched = false;
int attempts = 0;

void stopEventLoop() {
    [NSApp stop:nil];
    // AppKit checks stop only after dispatching an NSEvent. Timer/dispatch
    // callbacks alone do not wake run(), so explicitly post one final event.
    NSEvent* event = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                        location:NSZeroPoint
                                   modifierFlags:0
                                       timestamp:0
                                    windowNumber:0
                                         context:nil
                                         subtype:0
                                           data1:0
                                           data2:0];
    [NSApp postEvent:event atStart:YES];
}

void failure(const char* message) {
    if (commandOnly || !originalArguments.empty())
        std::fprintf(stderr, "%s\n", message);
    else {
        NSAlert* alert = [[NSAlert alloc] init];
        alert.messageText = @"OpenPaint could not start";
        alert.informativeText = [NSString stringWithUTF8String:message];
        [alert runModal];
    }
    exitCode = 1;
}
pid_t spawnEditor(const std::vector<std::string>& arguments) {
    // After exchange, exercise the new bootstrapper as well as its editor before
    // confirming success. Our retained lease prevents it from exchanging again.
    const auto executable = session.application + "/Contents/MacOS/" +
                            (session.activatedHere ? "OpenPaint" : "OpenPaintEditor");
    if (session.health.empty())
        unsetenv("OPENPAINT_MAC_HEALTH");
    else
        setenv("OPENPAINT_MAC_HEALTH", session.health.c_str(), 1);
    std::vector<char*> pointers;
    pointers.push_back(const_cast<char*>(executable.c_str()));
    for (const auto& argument : arguments)
        pointers.push_back(const_cast<char*>(argument.c_str()));
    pointers.push_back(nullptr);
    pid_t pid = 0;
    return posix_spawn(&pid, executable.c_str(), nullptr, nullptr, pointers.data(), environ) == 0
               ? pid
               : -1;
}
bool start(const std::vector<std::string>& arguments) {
    const auto pid = spawnEditor(arguments);
    if (pid <= 0)
        return false;
    children.push_back(pid);
    launched = true;
    return true;
}
void removeHealth() {
    if (!session.health.empty())
        unlink(session.health.c_str());
}
bool retry() {
    if (!session.unconfirmed || native::healthy(session) || ++attempts >= 2)
        return false;
    const auto application = session.application;
    removeHealth();
    session = {};
    // prepare() recovers the journal only when no remaining editor holds a lease.
    // It never kills or replaces a process that may contain unsaved artwork.
    return native::prepare(application, session) && start(originalArguments);
}
} // namespace

@interface OpenPaintLauncher : NSObject <NSApplicationDelegate>
@property(nonatomic, strong) NSMutableArray<NSURL*>* pendingURLs;
@property(nonatomic, strong) NSTimer* timer;
@end

@implementation OpenPaintLauncher
- (instancetype)init {
    self = [super init];
    if (self)
        _pendingURLs = [NSMutableArray array];
    return self;
}
- (void)application:(NSApplication*)application openURLs:(NSArray<NSURL*>*)urls {
    (void)application;
    for (NSURL* url in urls) {
        if (!url.isFileURL)
            continue;
        if (launched) {
            // A new document gets its own editor window. Existing unsaved
            // documents are never overwritten by a Finder/Open With event.
            if (!start({url.path.fileSystemRepresentation}))
                failure("The requested document could not be opened in a new window.");
        } else
            [self.pendingURLs addObject:url];
    }
}
- (void)application:(NSApplication*)application openFiles:(NSArray<NSString*>*)files {
    NSMutableArray<NSURL*>* urls = [NSMutableArray array];
    for (NSString* file in files)
        [urls addObject:[NSURL fileURLWithPath:file]];
    [self application:application openURLs:urls];
    [application replyToOpenOrPrint:NSApplicationDelegateReplySuccess];
}
- (void)applicationDidFinishLaunching:(NSNotification*)notification {
    (void)notification;
    // Launch Services delivers initial open-document events around did-finish.
    // Give that queue one turn before deciding a blank document is required.
    dispatch_after(
        dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
          if (self.pendingURLs.count) {
              for (NSURL* url in self.pendingURLs) {
                  std::vector<std::string> arguments{url.path.fileSystemRepresentation};
                  if (originalArguments.empty())
                      originalArguments = arguments;
                  if (!start(arguments))
                      exitCode = 1;
              }
              [self.pendingURLs removeAllObjects];
          } else if (!start(originalArguments))
              exitCode = 1;
          if (children.empty()) {
              if (!retry()) {
                  failure(
                      "The editor could not be launched. The previous application is retained.");
                  stopEventLoop();
                  return;
              }
              exitCode = 0;
          }
          self.timer = [NSTimer
              scheduledTimerWithTimeInterval:0.1
                                     repeats:YES
                                       block:^(NSTimer* timer) {
                                         for (auto iterator = children.begin();
                                              iterator != children.end();) {
                                             int status = 0;
                                             const auto result =
                                                 waitpid(*iterator, &status, WNOHANG);
                                             if (result == *iterator ||
                                                 (result < 0 && errno != EINTR)) {
                                                 if (result < 0 || !WIFEXITED(status) ||
                                                     WEXITSTATUS(status))
                                                     exitCode = result > 0 && WIFEXITED(status)
                                                                    ? WEXITSTATUS(status)
                                                                    : 1;
                                                 iterator = children.erase(iterator);
                                             } else
                                                 ++iterator;
                                         }
                                         if (children.empty()) {
                                             if (retry()) {
                                                 exitCode = 0;
                                                 return;
                                             }
                                             [timer invalidate];
                                             stopEventLoop();
                                         }
                                       }];
        });
}
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)application {
    (void)application;
    return NO;
}
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)application {
    (void)application;
    return children.empty() ? NSTerminateNow : NSTerminateCancel;
}
@end

int main(int argc, char** argv) {
    @autoreleasepool {
        for (int i = 1; i < argc; ++i) {
            // Finder's historical process serial argument is not an artwork path.
            if (std::string_view(argv[i]).starts_with("-psn_"))
                continue;
            originalArguments.emplace_back(argv[i]);
            const auto& arg = originalArguments.back();
            commandOnly |= arg == "--version" || arg == "-v" || arg == "--help" || arg == "-h";
        }
        const auto application = native::executableBundle();
        if (native::stagedBundle(application)) {
            commandOnly = true;
            failure("A staged application cannot be opened directly. Open your installed OpenPaint "
                    "application.");
            return exitCode;
        }
        if (commandOnly) {
            session.application = application;
            if (native::bundleVersion(application).empty()) {
                failure("This application package is incomplete.");
                return exitCode;
            }
            if (native::eligible(application)) {
                session.lease = native::runtimeLease(application);
                if (!session.lease) {
                    failure("An update operation is active. Try again when it finishes.");
                    return exitCode;
                }
            }
            const auto pid = spawnEditor(originalArguments);
            int status = 0;
            if (pid <= 0)
                return 1;
            while (waitpid(pid, &status, 0) < 0)
                if (errno != EINTR)
                    return 1;
            return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
        }
        if (!originalArguments.empty()) {
            // Explicit argv is already the complete launch request. Starting an
            // AppKit event loop here can also deliver startup open-file events;
            // those must not replace or duplicate the caller's exact arguments.
            for (int attempt = 0; attempt < 2; ++attempt) {
                if (!native::prepare(application, session)) {
                    failure("An update is busy or could not be safely activated. Try again after "
                            "other OpenPaint windows close.");
                    return exitCode;
                }
                const auto pid = spawnEditor(originalArguments);
                int status = 0, code = 1;
                if (pid > 0) {
                    pid_t waited;
                    do {
                        waited = waitpid(pid, &status, 0);
                    } while (waited < 0 && errno == EINTR);
                    if (waited == pid && WIFEXITED(status))
                        code = WEXITSTATUS(status);
                }
                const bool complete = !session.unconfirmed || native::healthy(session);
                removeHealth();
                if (complete || attempt != 0)
                    return code;
                session = {};
            }
        }
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
        if (!native::prepare(application, session)) {
            failure("An update is busy or could not be safely activated. Try again after other "
                    "OpenPaint windows close. Your artwork files were not changed.");
            return exitCode;
        }
        attempts = 0;
        __attribute__((objc_precise_lifetime)) OpenPaintLauncher* delegate =
            [[OpenPaintLauncher alloc] init];
        NSApp.delegate = delegate;
        [NSApp run];
        removeHealth();
        return exitCode;
    }
}
