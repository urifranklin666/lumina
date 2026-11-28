#pragma once

#include "filepicker.h"

#include <QVariantMap>

// Native open/save dialogs over org.freedesktop.portal.FileChooser (xdg-desktop-portal),
// following Omacut (MIT, David Heinemeier Hansson).
class PortalFilePicker : public FilePicker {
    Q_OBJECT
public:
    explicit PortalFilePicker(QObject *parent = nullptr);

    void openFile(const QString &title, const QString &folder, Callback done) override;
    void saveFile(const QString &title, const QString &folder, const QString &suggestedName, Callback done) override;

private slots:
    void onPortalResponse(uint code, const QVariantMap &results);

private:
    void request(const QString &method, const QString &title, QVariantMap options, Callback done);

    Callback m_pending;
    QString m_activeRequestPath;
    unsigned m_counter = 0;
};
