#include "portalshare.h"
#include <QCoreApplication>
#include <QFile>
#include <QRegularExpression>
#include <QWebChannel>
#include <QWebEngineScriptCollection>
#include <QtEndian>
#include <QTimer>

PortalShare::PortalShare(QWebEnginePage *p, std::function<bool(const QUrl &)> check)
    : QObject(p), page(p), trusted(std::move(check))
{
    QFile library(":/qtwebchannel/qwebchannel.js");
    QFile script(QCoreApplication::applicationDirPath()+"/portalshare.js");
    if (!library.open(QIODevice::ReadOnly) || !script.open(QIODevice::ReadOnly)) return;
    auto *channel = new QWebChannel(this);
    channel->registerObject("portal", this);
    page->setWebChannel(channel);
    QWebEngineScript bridge;
    bridge.setName("Pajee KDE screen sharing");
    bridge.setWorldId(QWebEngineScript::MainWorld);
    bridge.setInjectionPoint(QWebEngineScript::DocumentCreation);
    bridge.setRunsOnSubFrames(true);
    bridge.setSourceCode(QStringLiteral("(()=>{\n")+QString::fromUtf8(library.readAll())+"\n"+QString::fromUtf8(script.readAll())+"\n})();");
    page->scripts().insert(bridge);
    connect(page,&QWebEnginePage::loadStarted,this,&PortalShare::cancel);
    connect(&process,&QProcess::readyReadStandardOutput,this,&PortalShare::read);
    connect(&process,&QProcess::finished,this,[this](int code){
        const QString id = std::exchange(active,{});
        delivered.clear(); latest.clear(); buffer.clear(); waiting=false;
        if (!id.isEmpty()) emit ended(id,code==2?"cancelled":(code==0?"closed":"failed"));
    });
    connect(&process,&QProcess::errorOccurred,this,[this](auto e){
        if (e==QProcess::FailedToStart && !active.isEmpty()) emit ended(std::exchange(active,{}),"failed");
    });
}

PortalShare::~PortalShare()
{
    cancel();
    if (process.state()!=QProcess::NotRunning && !process.waitForFinished(500)) {
        process.kill(); process.waitForFinished(500);
    }
}

bool PortalShare::begin(const QString &id)
{
    static const QRegularExpression identifier("^[a-f0-9-]{36}$");
    if (!trusted(page->url()) || !identifier.match(id).hasMatch() || !active.isEmpty() ||
        process.state()!=QProcess::NotRunning) return false;
    active=id; surface="monitor"; waiting=false; buffer.clear(); latest.clear();
    process.start("/usr/bin/python3",{QCoreApplication::applicationDirPath()+"/screencast.py"});
    return true;
}

void PortalShare::stop(const QString &id) { if (!active.isEmpty() && id==active) cancel(); }

void PortalShare::cancel()
{
    delivered.clear(); latest.clear(); buffer.clear(); waiting=false;
    const QString id=std::exchange(active,{});
    if (process.state()!=QProcess::NotRunning) {
        process.terminate();
        const auto pid=process.processId();
        QTimer::singleShot(1500,this,[this,pid]{
            if (pid>0 && process.processId()==pid && active.isEmpty()) process.kill();
        });
    }
    if (!id.isEmpty()) emit ended(id,"closed");
}

void PortalShare::received(const QString &id)
{
    if (active != id || !waiting) return;
    if (previewFrame && trusted(page->url())) previewFrame(delivered, surface);
    delivered.clear();
    waiting = false;
    publish();
}

void PortalShare::read()
{
    buffer+=process.readAllStandardOutput();
    if (active.isEmpty() || !trusted(page->url())) { buffer.clear(); return; }
    while (buffer.size()>=4) {
        const quint32 n=qFromBigEndian<quint32>(buffer.constData());
        if (!n || n>8*1024*1024) { cancel(); return; }
        if (buffer.size()<4+qsizetype(n)) break;
        auto payload=buffer.mid(4,n);
        buffer.remove(0,4+n);
        if (payload=="window" || payload=="monitor") surface=QString::fromLatin1(payload);
        else latest=std::move(payload);
    }
    publish();
}

void PortalShare::publish()
{
    if (!waiting && !latest.isEmpty() && !active.isEmpty()) {
        waiting=true;
        delivered = std::exchange(latest, {});
        emit frame(active,surface,QString::fromLatin1(delivered.toBase64()));
    }
}
