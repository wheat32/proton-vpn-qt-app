#include <QtTest/QtTest>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <termios.h>
#include <unistd.h>
#include "cli/signinTerminal.h"

// SigninTerminal starts `protonvpn signin` in a session of its own, reading a
// pseudo-terminal of the app's: CLI 1.2.0 and newer only ask for a human
// verification when their input is a terminal. Whether the CLI's prompts
// then arrive on stderr (Python, which never takes the terminal as its
// controlling one) or on the terminal (behind a bash script, as in the
// Standalone AppImage, or through flatpak-spawn), the app must see them.
// Shells stand in for the CLI.

namespace
{
constexpr int START_TIMEOUT_MS  = 5000;
constexpr int FINISH_TIMEOUT_MS = 5000;
constexpr int READ_BUFFER_SIZE  = 64;
// How /proc/<pid>/stat numbers a terminal (see proc(5), tty_nr).
constexpr unsigned int TTY_NR_MINOR_LOW  = 0xffU;
constexpr int TTY_NR_MAJOR_SHIFT         = 8;
constexpr int TTY_NR_MINOR_HIGH_SHIFT    = 12;

// Says whether its input is a terminal and whether it leads a session of its
// own, then echoes the line it reads.
const QString PROBE_SCRIPT = QStringLiteral(
    "if [ -t 0 ]; then echo terminal; else echo pipe; fi; "
    "if [ \"$(cut -d' ' -f6 /proc/$$/stat)\" = \"$$\" ]; then echo own-session; fi; "
    "read line; echo \"read $line\"");
// Its controlling terminal's number: 0 for none (field 7 of /proc/<pid>/stat).
const QString CONTROLLING_TERMINAL_SCRIPT = QStringLiteral("cut -d' ' -f7 /proc/$$/stat");
// Prompts on its controlling terminal, as getpass() does when it has one.
const QString TERMINAL_PROMPT_SCRIPT = QStringLiteral(
    "printf 'Password: ' > /dev/tty; read -r line; echo \"read $line\"");

bool closesOnExec(const int fd)
{
    return (::fcntl(fd, F_GETFD) & FD_CLOEXEC) != 0;
}

// The number /proc/<pid>/stat gives the terminal open at `fd`.
QString ttyNumber(const int fd)
{
    struct stat info{};
    if (::fstat(fd, &info) != 0)
    {
        return {};
    }
    const unsigned int major = ::major(info.st_rdev);
    const unsigned int minor = ::minor(info.st_rdev);
    const unsigned int number = (minor & TTY_NR_MINOR_LOW) | (major << TTY_NR_MAJOR_SHIFT)
                                | ((minor & ~TTY_NR_MINOR_LOW) << TTY_NR_MINOR_HIGH_SHIFT);
    return QString::number(number);
}

// Runs `script` with `shell` as the sign-in CLI would be run, and returns its output.
QString runAsCli(const QString& shell, const QString& script, const SigninTerminal::Ends& ends, const QByteArray& answer)
{
    QProcess process;
    SigninTerminal::setUpChild(&process, ends.terminal);
    process.start(shell, {QStringLiteral("-c"), script});
    ::close(ends.terminal);
    if (process.waitForStarted(START_TIMEOUT_MS) == false)
    {
        return {};
    }
    if (::write(ends.controller, answer.constData(), static_cast<size_t>(answer.size())) != answer.size())
    {
        return {};
    }
    process.waitForFinished(FINISH_TIMEOUT_MS);
    return QString::fromUtf8(process.readAllStandardOutput());
}
} // namespace

class TstSigninTerminal : public QObject
{
    Q_OBJECT

private slots:
    void create_givesTerminalForInput()
    {
        const std::optional<SigninTerminal::Ends> ends = SigninTerminal::create();
        QVERIFY(ends.has_value());
        QVERIFY(::isatty(ends->terminal) == 1);
        // Neither end leaks into the other processes the app starts.
        QVERIFY(closesOnExec(ends->controller));
        QVERIFY(closesOnExec(ends->terminal));
        // Read when the event loop says there is something, never waited on.
        QVERIFY((::fcntl(ends->controller, F_GETFL) & O_NONBLOCK) != 0);
        ::close(ends->terminal);
        ::close(ends->controller);
    }

    void create_echoAndOutputProcessingAreOff()
    {
        // Answers (a password) never come back to the app, and a newline the
        // CLI writes stays a newline.
        const std::optional<SigninTerminal::Ends> ends = SigninTerminal::create();
        QVERIFY(ends.has_value());
        termios attributes{};
        QCOMPARE(::tcgetattr(ends->terminal, &attributes), 0);
        QCOMPARE(attributes.c_lflag & ECHO, tcflag_t{0});
        QCOMPARE(attributes.c_oflag & OPOST, tcflag_t{0});
        ::close(ends->terminal);
        ::close(ends->controller);
    }

    void create_answerWritten_isReadAsLine()
    {
        const std::optional<SigninTerminal::Ends> ends = SigninTerminal::create();
        QVERIFY(ends.has_value());
        const QByteArray answer("hunter2\n");
        QCOMPARE(::write(ends->controller, answer.constData(), answer.size()), answer.size());
        std::array<char, READ_BUFFER_SIZE> buffer{};
        const ssize_t count = ::read(ends->terminal, buffer.data(), buffer.size());
        QCOMPARE(QByteArray(buffer.data(), static_cast<qsizetype>(count)), answer);
        // Echo is off: nothing came back.
        QByteArray echoed;
        QVERIFY(SigninTerminal::readOutput(ends->controller, echoed));
        QVERIFY(echoed.isEmpty());
        ::close(ends->terminal);
        ::close(ends->controller);
    }

    void setUpChild_terminal_isInputInOwnSession()
    {
        const std::optional<SigninTerminal::Ends> ends = SigninTerminal::create();
        QVERIFY(ends.has_value());
        QCOMPARE(runAsCli(QStringLiteral("sh"), PROBE_SCRIPT, *ends, "hello\n"),
                 QStringLiteral("terminal\nown-session\nread hello\n"));
        ::close(ends->controller);
    }

    void setUpChild_controllingTerminal_isNeverTheAppsOwn()
    {
        // The CLI has none, or (behind a shell) the app's terminal; never the
        // one the app was started from, where getpass() would ask the user.
        const std::optional<SigninTerminal::Ends> ends = SigninTerminal::create();
        QVERIFY(ends.has_value());
        const QString own = ttyNumber(ends->terminal);
        const QString number = runAsCli(QStringLiteral("sh"), CONTROLLING_TERMINAL_SCRIPT, *ends, "\n").trimmed();
        QVERIFY2(number == QStringLiteral("0") || number == own, qPrintable(number));
        ::close(ends->controller);
    }

    void setUpChild_promptOnTerminal_reachesApp()
    {
        // bash, as a session leader, takes its input terminal as its
        // controlling one, as the Standalone AppImage's launcher does; getpass()
        // in the CLI then prompts there.
        const QString bash = QStandardPaths::findExecutable(QStringLiteral("bash"));
        if (bash.isEmpty() == true)
        {
            QSKIP("bash is not installed");
        }
        const std::optional<SigninTerminal::Ends> ends = SigninTerminal::create();
        QVERIFY(ends.has_value());
        QProcess process;
        SigninTerminal::setUpChild(&process, ends->terminal);
        process.start(bash, {QStringLiteral("-c"), TERMINAL_PROMPT_SCRIPT});
        ::close(ends->terminal);
        QVERIFY(process.waitForStarted(START_TIMEOUT_MS));

        QByteArray output;
        QTRY_VERIFY_WITH_TIMEOUT((SigninTerminal::readOutput(ends->controller, output), output == "Password: "),
                                 FINISH_TIMEOUT_MS);
        const QByteArray answer("hunter2\n");
        QCOMPARE(::write(ends->controller, answer.constData(), answer.size()), answer.size());
        QVERIFY(process.waitForFinished(FINISH_TIMEOUT_MS));
        QCOMPARE(QString::fromUtf8(process.readAllStandardOutput()), QStringLiteral("read hunter2\n"));
        // Its last process gone, the terminal has nothing more to give.
        QByteArray rest;
        QCOMPARE(SigninTerminal::readOutput(ends->controller, rest), false);
        QVERIFY(rest.isEmpty());
        ::close(ends->controller);
    }

    void setUpChild_noTerminal_readsPipe()
    {
        QProcess process;
        SigninTerminal::setUpChild(&process, SigninTerminal::NO_TERMINAL);
        process.start(QStringLiteral("sh"), {QStringLiteral("-c"), PROBE_SCRIPT});
        QVERIFY(process.waitForStarted(START_TIMEOUT_MS));
        process.write("hello\n");
        process.closeWriteChannel();
        QVERIFY(process.waitForFinished(FINISH_TIMEOUT_MS));
        QCOMPARE(QString::fromUtf8(process.readAllStandardOutput()),
                 QStringLiteral("pipe\nown-session\nread hello\n"));
    }
};

QTEST_MAIN(TstSigninTerminal)
#include "tst_signinTerminal.moc"
