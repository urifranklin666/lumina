// xdg-desktop-portal FileChooser client adapted from Omacut (MIT, David Heinemeier Hansson).
#include "portalfilepicker.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDir>
#include <QFileInfo>
#include <QUrl>

PortalFilePicker::PortalFilePicker(QObject *parent) : FilePicker(parent) {}

void PortalFilePicker::openFile(const QString &title, const QString &folder, Callback done) {
    QVariantMap options;
    if (!folder.isEmpty() && QFileInfo::exists(folder)) {
        QByteArray raw = QDir::cleanPath(folder).toUtf8();
        raw.append('\0');
        options.insert(QStringLiteral("current_folder"), raw);
    }
    request(QStringLiteral("OpenFile"), title, options, std::move(done));
}

void PortalFilePicker::saveFile(const QString &title, const QString &folder, const QString &suggestedName, Callback done) {
    QVariantMap options;
    if (!suggestedName.isEmpty())
        options.insert(QStringLiteral("current_name"), suggestedName);
    if (!folder.isEmpty() && QFileInfo::exists(folder)) {
        QByteArray raw = QDir::cleanPath(folder).toUtf8();
        raw.append('\0');
        options.insert(QStringLiteral("current_folder"), raw);
    }
    request(QStringLiteral("SaveFile"), title, options, std::move(done));
}

void PortalFilePicker::request(const QString &method, const QString &title, QVariantMap options, Callback done) {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        done({}, tr("Desktop file portal is not available on the session D-Bus."));
        return;
    }

    if (!m_activeRequestPath.isEmpty()) {
        bus.disconnect(QStringLiteral("org.freedesktop.portal.Desktop"), m_activeRequestPath,
                       QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
                       this, SLOT(onPortalResponse(uint,QVariantMap)));
        m_activeRequestPath.clear();
    }

    const QString token = QStringLiteral("lumina_%1").arg(++m_counter);
    options.insert(QStringLiteral("handle_token"), token);

    // Subscribe to the deterministic request path before sending the call so a
    // fast portal reply cannot race ahead of our connection.
    QString sender = bus.baseService();
    if (sender.startsWith(':'))
        sender.remove(0, 1);
    sender.replace('.', '_');
    const QString predictedPath = QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);
    bus.connect(QStringLiteral("org.freedesktop.portal.Desktop"), predictedPath,
                QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
                this, SLOT(onPortalResponse(uint,QVariantMap)));
    m_activeRequestPath = predictedPath;
    m_pending = std::move(done);

    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.portal.Desktop"),
        QStringLiteral("/org/freedesktop/portal/desktop"),
        QStringLiteral("org.freedesktop.portal.FileChooser"),
        method);
    call << QString() << title << options;

    const QDBusMessage reply = bus.call(call);
    if (reply.type() == QDBusMessage::ErrorMessage || reply.arguments().isEmpty()) {
        bus.disconnect(QStringLiteral("org.freedesktop.portal.Desktop"), predictedPath,
                       QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
                       this, SLOT(onPortalResponse(uint,QVariantMap)));
        m_activeRequestPath.clear();
        auto cb = std::move(m_pending);
        m_pending = {};
        if (cb)
            cb({}, reply.errorMessage().isEmpty() ? tr("Could not open the desktop file dialog.") : reply.errorMessage());
        return;
    }

    const QString actualPath = reply.arguments().first().value<QDBusObjectPath>().path();
    if (!actualPath.isEmpty() && actualPath != predictedPath) {
        bus.disconnect(QStringLiteral("org.freedesktop.portal.Desktop"), predictedPath,
                       QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
                       this, SLOT(onPortalResponse(uint,QVariantMap)));
        bus.connect(QStringLiteral("org.freedesktop.portal.Desktop"), actualPath,
                    QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
                    this, SLOT(onPortalResponse(uint,QVariantMap)));
        m_activeRequestPath = actualPath;
    }
}

void PortalFilePicker::onPortalResponse(uint code, const QVariantMap &results) {
    auto bus = QDBusConnection::sessionBus();
    if (!m_activeRequestPath.isEmpty()) {
        bus.disconnect(QStringLiteral("org.freedesktop.portal.Desktop"), m_activeRequestPath,
                       QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"),
                       this, SLOT(onPortalResponse(uint,QVariantMap)));
        m_activeRequestPath.clear();
    }

    auto cb = std::move(m_pending);
    m_pending = {};
    if (!cb)
        return;

    // Code 1 means user cancelled; code 2 means portal aborted.
    if (code != 0) {
        cb({}, {});
        return;
    }

    const QStringList uris = results.value(QStringLiteral("uris")).toStringList();
    if (uris.isEmpty()) {
        cb({}, {});
        return;
    }
    cb(QUrl(uris.first()).toLocalFile(), {});
}
