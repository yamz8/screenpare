#pragma once

#include <QObject>
#include <QUrl>

// Opens the desktop's file chooser. Abstract so the tests can hand the
// backend a fake one.
class FilePicker : public QObject {
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}
    virtual ~FilePicker() = default;

    virtual void openMedia() = 0;

signals:
    void openSelected(const QUrl &url);
    void failed(const QString &message);
};
