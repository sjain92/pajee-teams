#include "diagnostics.h"
#include <QApplication>
#include <QDateTime>
#include <QDialog>
#include <QFileDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QSaveFile>
#include <QTimer>
#include <QVBoxLayout>
#include <QWebEngineFrame>
#include <QWebEnginePage>
#include <QWebEngineScriptCollection>
#include <QWebEngineView>
#include <memory>

void prepareDiagnostics(QWebEnginePage *page)
{
    QFile file(QCoreApplication::applicationDirPath() + "/diagnostics.js");
    if (!file.open(QIODevice::ReadOnly)) return;
    QWebEngineScript script;
    script.setName("Pajee local call statistics");
    script.setRunsOnSubFrames(true);
    script.setInjectionPoint(QWebEngineScript::DocumentCreation);
    script.setWorldId(QWebEngineScript::MainWorld);
    script.setSourceCode(QString::fromUtf8(file.readAll()));
    page->scripts().insert(script);
}

static void collectFrames(QWebEngineFrame frame, QList<QWebEngineFrame> &frames)
{
    static const QStringList hosts = {"teams.cloud.microsoft","teams.microsoft.com","teams.live.com"};
    if (frame.url().scheme() == "https" && hosts.contains(frame.url().host())) frames.append(frame);
    for (const auto &child : frame.children()) collectFrames(child, frames);
}

void configureMicrophone(QWebEnginePage *page, bool enabled)
{
    const QString name = "Pajee meeting microphone";
    auto &scripts = page->scripts();
    for (const auto &previous : scripts.find(name)) scripts.remove(previous);
    QFile file(QCoreApplication::applicationDirPath() + "/preferred-mic.js");
    if (!file.open(QIODevice::ReadOnly)) return;
    QWebEngineScript script;
    script.setName(name);
    script.setRunsOnSubFrames(true);
    script.setInjectionPoint(QWebEngineScript::DocumentCreation);
    script.setWorldId(QWebEngineScript::MainWorld);
    const QString value = enabled ? "true" : "false";
    script.setSourceCode(QString::fromUtf8(file.readAll()).replace("PAJEE_MIC_ENABLED", value));
    scripts.insert(script);
    QList<QWebEngineFrame> frames;
    collectFrames(page->mainFrame(), frames);
    for (auto frame : frames)
        frame.runJavaScript("if(window.__pajeeMicPreference) window.__pajeeMicPreference.enabled="+value);
}

void showDiagnostics(QWidget *parent, const QList<QWebEngineView *> &views)
{
    auto *dialog = new QDialog(parent);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("Call diagnostics and feedback");
    dialog->resize(580,400);
    auto *layout = new QVBoxLayout(dialog);
    auto *report = new QPlainTextEdit(dialog);
    report->setReadOnly(true);
    layout->addWidget(report);
    auto *refresh = new QPushButton("Measure again", dialog);
    layout->addWidget(refresh);
    layout->addWidget(new QLabel("Your call feedback", dialog));
    auto *notes = new QPlainTextEdit(dialog);
    layout->addWidget(notes);
    auto *save = new QPushButton("Save report locally…", dialog);
    layout->addWidget(save);
    QList<QPointer<QWebEngineView>> pages;
    for (auto *view : views) pages.append(view);
    QObject::connect(refresh, &QPushButton::clicked, dialog, [=]{
        QList<QWebEngineFrame> frames;
        for (const auto &view : pages) if (view) collectFrames(view->page()->mainFrame(), frames);
        refresh->setEnabled(false);
        report->setPlainText(QDateTime::currentDateTime().toString(Qt::ISODate) +
            "\nNo observable WebRTC connection in this account's Teams windows.");
        for (auto frame : frames) frame.runJavaScript("window.__pajeeCallStats?.refresh()");
        QTimer::singleShot(900, dialog, [=]{
            refresh->setEnabled(true);
            auto found = std::make_shared<bool>(false);
            for (auto frame : frames) {
                if (!frame.isValid()) continue;
                frame.runJavaScript("window.__pajeeCallStats?.read() || []", [guard=QPointer(report), found](const QVariant &data){
                    if (!guard) return;
                    for (const auto &value : data.toList()) {
                        const auto r = value.toMap();
                        if (!*found) { guard->setPlainText(QDateTime::currentDateTime().toString(Qt::ISODate)); *found=true; }
                        auto metric = [&r](const QString &key){
                            const auto val = r.value(key);
                            return val.isNull() ? QString("unavailable") : val.toString();
                        };
                        guard->appendPlainText(QString("\nConnection %1\nReceived packets %2 · Lost packets %3 · Sent bytes %4\nJitter %5 ms · Round trip %6 ms · Estimated outgoing capacity %7 kbps")
                            .arg(metric("state"),metric("packetsIn"),metric("packetsLost"),metric("bytesOut"),metric("jitterMs"),metric("rttMs"),metric("availableKbps")));
                    }
                });
            }
        });
    });
    QObject::connect(save,&QPushButton::clicked,dialog,[=]{
        const auto path = QFileDialog::getSaveFileName(dialog,"Save local feedback","pajee-call-feedback.txt");
        if (path.isEmpty()) return;
        QSaveFile file(path);
        const auto text = (report->toPlainText()+"\n\n"+notes->toPlainText()+"\n").toUtf8();
        if (!file.open(QIODevice::WriteOnly) ||
            !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
            file.write(text)!=text.size() || !file.commit())
            QMessageBox::warning(dialog,"Call report","Could not save the report.");
    });
    dialog->show();
    refresh->click();
}
