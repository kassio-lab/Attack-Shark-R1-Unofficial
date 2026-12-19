#include "app/desktop_session.h"

#include <grp.h>
#include <pwd.h>
#include <unistd.h>

#include <QByteArray>
#include <QString>

namespace r1::app {

namespace {

// Resolve the account that owns the graphical session. The launcher may be
// invoked through sudo (SUDO_USER) or through a polkit helper (PKEXEC_UID),
// and in both cases the child process starts as root while the desktop user
// is recorded in the environment.
QString sessionOwnerName()
{
    const QByteArray fromSudo = qgetenv("SUDO_USER");
    if (!fromSudo.isEmpty())
        return QString::fromLocal8Bit(fromSudo);

    const QByteArray fromPolkit = qgetenv("PKEXEC_UID");
    if (fromPolkit.isEmpty())
        return {};

    bool numeric = false;
    const uint identifier = fromPolkit.toUInt(&numeric);
    if (!numeric)
        return {};

    const passwd *owner = ::getpwuid(static_cast<uid_t>(identifier));
    if (!owner || !owner->pw_name)
        return {};
    return QString::fromLocal8Bit(owner->pw_name);
}

void defineIfAbsent(const char *key, const QString &value)
{
    if (qEnvironmentVariableIsEmpty(key))
        qputenv(key, value.toLocal8Bit());
}

} // namespace

void adoptDesktopUserEnvironment()
{
    if (::geteuid() != 0)
        return;

    const QString owner = sessionOwnerName();
    if (owner.isEmpty())
        return;

    const passwd *account = ::getpwnam(owner.toUtf8().constData());
    if (!account || !account->pw_dir)
        return;

    const QString homeDirectory = QString::fromLocal8Bit(account->pw_dir);
    const QByteArray ownerBytes = owner.toLocal8Bit();
    const QString sessionRuntime =
        QStringLiteral("/run/user/") + QString::number(account->pw_uid);

    // Identity
    qputenv("HOME", homeDirectory.toLocal8Bit());
    qputenv("USER", ownerBytes);
    qputenv("LOGNAME", ownerBytes);

    // XDG base directories. Only filled in when the launcher left them empty
    // so an already-correct session is never overwritten.
    defineIfAbsent("XDG_CONFIG_HOME", homeDirectory + QStringLiteral("/.config"));
    defineIfAbsent("XDG_DATA_HOME", homeDirectory + QStringLiteral("/.local/share"));
    defineIfAbsent("XDG_CACHE_HOME", homeDirectory + QStringLiteral("/.cache"));
    defineIfAbsent("XDG_RUNTIME_DIR", sessionRuntime);
    defineIfAbsent("DBUS_SESSION_BUS_ADDRESS",
                   QStringLiteral("unix:path=") + sessionRuntime + QStringLiteral("/bus"));
    defineIfAbsent("XDG_DATA_DIRS",
                   QStringLiteral("/usr/local/share:/usr/share:") + homeDirectory
                       + QStringLiteral("/.local/share"));
}

void dropToDesktopUserIfRoot()
{
    if (::geteuid() != 0)
        return;

    const QString owner = sessionOwnerName();
    if (owner.isEmpty())
        return;

    const QByteArray ownerBytes = owner.toUtf8();
    const passwd *account = ::getpwnam(ownerBytes.constData());
    if (!account)
        return;

    // Switch the supplementary groups first, then the primary group, and only
    // then the user id. Any failure leaves the process as root, which is
    // acceptable: the GUI still starts, it simply cannot reach the tray.
    if (::initgroups(ownerBytes.constData(), account->pw_gid) != 0)
        return;
    if (::setgid(account->pw_gid) != 0)
        return;
    if (::setuid(account->pw_uid) != 0)
        return;
}

} // namespace r1::app
