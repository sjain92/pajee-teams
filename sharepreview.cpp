#include "sharepreview.h"
#include "portalshare.h"
#include <QBuffer>
#include <QImageReader>
#include <QLabel>
#include <QMainWindow>
#include <QPushButton>
#include <QVBoxLayout>

SharePreview::SharePreview(QMainWindow *window, PortalShare *capture)
    : QDockWidget("Sharing preview", window)
{
    auto *panel = new QWidget(this);
    auto *layout = new QVBoxLayout(panel);
    picture = new QLabel(panel);
    picture->setFixedSize(256, 144);
    picture->setAlignment(Qt::AlignCenter);
    layout->addWidget(picture, 0, Qt::AlignCenter);
    auto *stop = new QPushButton("Stop sharing", panel);
    layout->addWidget(stop);
    layout->addStretch();
    setWidget(panel);
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    window->addDockWidget(Qt::RightDockWidgetArea, this);
    hide();
    refresh.setSingleShot(true);
    refresh.setInterval(250);
    connect(&refresh, &QTimer::timeout, this, &SharePreview::paintLatest);

    connect(stop, &QPushButton::clicked, capture, &PortalShare::cancel);
    connect(capture, &PortalShare::ended, this, [this] {
        active = false;
        hide();
        picture->clear();
        refresh.stop();
        latest.clear();
    });
    capture->previewFrame = [guard = QPointer(this)](const QByteArray &jpeg, const QString &surface) {
        if (guard) guard->updateFrame(jpeg, surface);
    };
}

void SharePreview::updateFrame(const QByteArray &jpeg, const QString &surface)
{
    latest = jpeg;
    if (!active) {
        active = true;
        setWindowTitle(surface == "window" ? "Sharing preview · Window" : "Sharing preview · Screen");
        show();
        paintLatest();
    } else if (isVisible() && !refresh.isActive()) {
        refresh.start();
    }
}

void SharePreview::paintLatest()
{
    if (!isVisible() || latest.isEmpty()) return;
    QBuffer data;
    data.setData(latest);
    data.open(QIODevice::ReadOnly);
    QImageReader reader(&data, "JPEG");
    reader.setScaledSize(reader.size().scaled(picture->size(), Qt::KeepAspectRatio));
    const QImage thumbnail = reader.read();
    if (!thumbnail.isNull()) picture->setPixmap(QPixmap::fromImage(thumbnail));
}

void SharePreview::reopen()
{
    if (!active) return;
    if (auto *owner = parentWidget()->window()) {
        if (owner->isMinimized()) owner->showNormal();
        owner->show();
        owner->raise();
    }
    show();
    raise();
    paintLatest();
}
