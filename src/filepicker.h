#pragma once

#include <QObject>
#include <QString>
#include <functional>

// Abstract file chooser so tests can inject a deterministic fake without D-Bus.
// Pattern adapted from Omacut (MIT, David Heinemeier Hansson).
class FilePicker : public QObject {
    Q_OBJECT
public:
    using Callback = std::function<void(const QString &path, const QString &error)>;
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}
    ~FilePicker() override = default;

    virtual void openFile(const QString &title, const QString &folder, Callback done) = 0;
    virtual void saveFile(const QString &title, const QString &folder, const QString &suggestedName, Callback done) = 0;
};
