#pragma once

// signinTerminal.h
// How `protonvpn signin` is started: in a session of its own, with a
// pseudo-terminal of the app's as its standard input. Lives in its own header
// so it can be unit tested.
//
// - Its own session (setsid()), so it has no controlling terminal: started
//   from an app launched in a terminal, it would otherwise inherit that one,
//   and Python's getpass() would ask for the password there. Without one,
//   getpass() writes its prompt to stderr and reads standard input.
// - A terminal as standard input: CLI 1.2.0 and newer only ask for a human
//   verification when their input is one. Older CLIs read it just as they
//   read a pipe. Python, which the CLI is, leaves it at that, and getpass()
//   behaves as above. Others do not: started as a session leader, bash makes
//   its input terminal its controlling one (the Standalone AppImage starts
//   the CLI with a bash script), and so does the host side of flatpak-spawn
//   for every command the Flatpak runs. getpass() then prompts on the
//   terminal itself. So the app reads its end of the terminal too (see
//   readOutput()), and the prompts reach it either way.
// - SIGINT as by default: VpnManager stops the CLI with it, which the CLI
//   would ignore if the app was started with it ignored (as a script's
//   background job is), since ignored signals are inherited.

#include <QByteArray>
#include <QProcess>
#include <array>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <optional>
#include <termios.h>
#include <unistd.h>

namespace SigninTerminal
{
// No terminal: the CLI reads QProcess's pipe instead.
constexpr int NO_TERMINAL = -1;

namespace Detail
{
// Room for a pseudo-terminal's path, e.g. "/dev/pts/7".
constexpr int NAME_SIZE = 64;
// How much of the terminal's output is read at once.
constexpr int READ_CHUNK = 256;
} // namespace Detail

// A pseudo-terminal's two ends: `controller` is the app's, which answers are
// written to, and `terminal` the CLI's standard input.
struct Ends
{
    int controller;
    int terminal;
};

// Opens one. Echo is off, so the answers the app writes never come back to it
// (nor does a password), and output is passed on as written, so a newline
// stays a newline. The app's end does not block, for readOutput(). Both ends
// close on exec; nothing when the system has no pseudo-terminal to give.
inline std::optional<Ends> create()
{
    const int controller = ::posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC);
    if (controller < 0)
    {
        return std::nullopt;
    }
    std::array<char, Detail::NAME_SIZE> name{};
    const bool named = ::grantpt(controller) == 0 && ::unlockpt(controller) == 0
                       && ::ptsname_r(controller, name.data(), name.size()) == 0
                       && ::fcntl(controller, F_SETFL, ::fcntl(controller, F_GETFL) | O_NONBLOCK) == 0;
    const int terminal = named == true ? ::open(name.data(), O_RDWR | O_NOCTTY | O_CLOEXEC) : NO_TERMINAL;
    if (terminal < 0)
    {
        ::close(controller);
        return std::nullopt;
    }
    termios attributes{};
    if (::tcgetattr(terminal, &attributes) == 0)
    {
        attributes.c_lflag &= ~static_cast<tcflag_t>(ECHO);
        attributes.c_oflag &= ~static_cast<tcflag_t>(OPOST);
        ::tcsetattr(terminal, TCSANOW, &attributes);
    }
    return Ends{.controller = controller, .terminal = terminal};
}

// What the CLI wrote to the terminal and has not been read yet, appended to
// `output`. False once nothing more can come: every process with the
// terminal open has exited.
inline bool readOutput(const int controller, QByteArray& output)
{
    std::array<char, Detail::READ_CHUNK> buffer{};
    while (true)
    {
        const ssize_t count = ::read(controller, buffer.data(), buffer.size());
        if (count > 0)
        {
            output.append(buffer.data(), static_cast<qsizetype>(count));
            continue;
        }
        if (count < 0 && errno == EINTR) continue;
        if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return true;
        // End of file, or EIO: the terminal side has no one left.
        return false;
    }
}

// Has `process` start as described above, reading `terminal` (or for
// NO_TERMINAL, QProcess's pipe). The parent closes its copy of `terminal`
// once the process has started.
inline void setUpChild(QProcess* process, const int terminal)
{
    process->setChildProcessModifier([terminal]()
    {
        ::setsid();
        ::signal(SIGINT, SIG_DFL);
        // QProcess has already set up the standard channels by now, so this one stays.
        if (terminal != NO_TERMINAL)
        {
            ::dup2(terminal, STDIN_FILENO);
        }
    });
}
} // namespace SigninTerminal
