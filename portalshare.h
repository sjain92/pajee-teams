#pragma once
#include <QPointer>
#include <QProcess>
#include <QWebEnginePage>
#include <functional>

// This object exposes only the selected portal session. It owns no device or file APIs.
class PortalShare final : public QObject {
    Q_OBJECT
public:
    PortalShare(QWebEnginePage *page, std::function<bool(const QUrl &)> trusted);
    ~PortalShare() override;
    Q_INVOKABLE bool begin(const QString &id);
    Q_INVOKABLE void stop(const QString &id);
    Q_INVOKABLE void received(const QString &id);
    void cancel();
    std::function<void(const QByteArray &, const QString &)> previewFrame;
signals:
    void frame(QString id, QString surface, QString jpeg);
    void ended(QString id, QString reason);
private:
    void read();
    void publish();
    QWebEnginePage *page;
    std::function<bool(const QUrl &)> trusted;
    QProcess process;
    QByteArray buffer, latest, delivered;
    QString active, surface;
    bool waiting = false;
};
