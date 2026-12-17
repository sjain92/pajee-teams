#pragma once

#include <QDockWidget>
#include <QTimer>

class QLabel;
class PortalShare;
class QMainWindow;

class SharePreview final : public QDockWidget
{
    Q_OBJECT
public:
    SharePreview(QMainWindow *window, PortalShare *capture);
    void reopen();
private:
    void updateFrame(const QByteArray &jpeg, const QString &surface);
    bool active = false;
    void paintLatest();
    QByteArray latest;
    QTimer refresh;
    QLabel *picture;
};
