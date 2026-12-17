#include "passkey.h"
#include "diagnostics.h"
#include "sharepicker.h"
#include "portalshare.h"
#include "sharepreview.h"
#include <QDeadlineTimer>
#include <QRegularExpression>
#include <QWebEngineWebAuthUxRequest>
#include <QInputDialog>
#include <QAbstractItemModel>
#include <QApplication>
#include <QCloseEvent>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>
#include <QMetaEnum>
#include <QListView>
#include <QMainWindow>
#include <QMenuBar>
#include <QMessageBox>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QSystemTrayIcon>
#include <QTabWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QWebEngineDesktopMediaRequest>
#include <QWebEngineDownloadRequest>
#include <QWebEngineFullScreenRequest>
#include <QWebEngineNewWindowRequest>
#include <QWebEngineNotification>
#include <QWebEnginePermission>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QWebEngineView>
#include <memory>

static const QUrl home("https://teams.cloud.microsoft/");
static const QString service = "com.pajee.Teams";

static bool teamsOrigin(const QUrl &url)
{
    static const QStringList hosts = {"teams.cloud.microsoft", "teams.microsoft.com", "teams.live.com"};
    return url.isValid() && url.scheme() == "https" && url.userInfo().isEmpty()
        && url.port(443) == 443 && hosts.contains(url.host());
}

// Keep the web sandbox isolated from local files and desktop protocol handlers.
class WebPage final : public QWebEnginePage
{
public:
    using QWebEnginePage::QWebEnginePage;
protected:
    bool acceptNavigationRequest(const QUrl &url, NavigationType, bool mainFrame) override
    {
        if (!mainFrame)
            return url.scheme() != "file" && url.scheme() != "qrc";
        return url.scheme() == "https" || url == QUrl("about:blank");
    }
};

class TeamsWindow final : public QMainWindow
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.pajee.Teams")
public:
    explicit TeamsWindow(QWebEngineProfile &profile, const QString &account) : profile(profile), account(account), tray(windowIcon(), this)
    {
        setWindowTitle("Pajee Teams");
        resize(1180, 800);
        restoreGeometry(QSettings().value("window/geometry").toByteArray());
        view = createView(this);
        setCentralWidget(view);
        auto *appMenu = menuBar()->addMenu("&Teams");
        auto *preview = appMenu->addAction("Show sharing preview", this, [this]{
            for (auto *preview : findChildren<SharePreview *>()) preview->reopen();
        });
        auto *stopSharing = appMenu->addAction("Stop desktop sharing", this, [this]{
            for (auto *capture : findChildren<PortalShare *>()) capture->cancel();
        });
        auto *compat = appMenu->addAction("Use Qt sharing picker for computer audio");
        compat->setCheckable(true);
        compat->setChecked(QSettings().value("sharing/useQtPicker", false).toBool());
        connect(compat, &QAction::toggled, this, [this](bool enabled){
            QSettings().setValue("sharing/useQtPicker", enabled);
            QMessageBox::information(this,"Sharing mode","The selection applies to newly opened meeting windows or after restarting Pajee Teams.");
        });
        auto *showApp = appMenu->addAction("Show Pajee Teams", this, [this]{ activate(); });
        appMenu->addAction("Reload", QKeySequence::Refresh, view, &QWebEngineView::reload);
        appMenu->addAction("Back", QKeySequence::Back, view, &QWebEngineView::back);
        appMenu->addAction("Open chat or meeting link in new window…", this, [this]{
            const QString address = QInputDialog::getText(this, "Open Teams link", "Paste an HTTPS link copied from Teams").trimmed();
            if (address.isEmpty()) return;
            const QUrl url(address, QUrl::StrictMode);
            if (teamsOrigin(url)) popup()->load(url);
            else QMessageBox::warning(this, "Teams link", "Choose an HTTPS link on a Microsoft Teams host.");
        });
        appMenu->addAction("Open account window…", this, [this]{
            auto names = QSettings().value("accounts/names", QStringList{"primary"}).toStringList();
            bool ok = false;
            auto name = QInputDialog::getItem(this, "Open Teams account", "Local profile name (letters, digits, or hyphens)", names, 0, true, &ok).trimmed().toLower();
            if (!ok || name.isEmpty()) return;
            if (!QRegularExpression("^[a-z0-9][a-z0-9-]{0,31}$").match(name).hasMatch()) {
                QMessageBox::warning(this, "Profile name", "Use 1–32 letters, digits, or hyphens.");
                return;
            }
            if (!names.contains(name)) { names.append(name); QSettings().setValue("accounts/names",names); }
            QProcess::startDetached(QDir::homePath()+"/.local/bin/pajee-teams", {"--account", name});
        });
        auto *studio = menuBar()->addMenu("&Studio");
        studio->addAction("Open media studio…", this, [this]{
            if (!QProcess::startDetached("/usr/bin/python3", {QCoreApplication::applicationDirPath()+"/studio/studio.py"}))
                QMessageBox::warning(this,"Media studio","Could not start the media studio.");
        });
        studio->addAction("Call diagnostics and feedback…", this, [this]{
            showDiagnostics(this,findChildren<QWebEngineView *>());
        });
        auto *browser = appMenu->addAction("Open signed-in browser", this, [this]{
            QProcess::startDetached(QDir::homePath() + "/.local/bin/pajee-teams", {"--browser-window","--account",this->account});
        });
        keepOpen = appMenu->addAction("Keep running in tray when closed");
        keepOpen->setCheckable(true);
        keepOpen->setChecked(QSettings().value("tray/keepOpen", false).toBool());
        connect(keepOpen, &QAction::toggled, this, [](bool value){ QSettings().setValue("tray/keepOpen", value); });
        auto *quit = appMenu->addAction("Quit Pajee Teams", QKeySequence::Quit, qApp, &QApplication::quit);
        auto *audio = menuBar()->addMenu("&Audio");
        auto *prefer = audio->addAction("Prefer noise-suppressed microphone in meetings");
        prefer->setCheckable(true);
        prefer->setChecked(QSettings().value("audio/preferNoiseSuppression", true).toBool());
        connect(prefer, &QAction::toggled, this, [this](bool enabled){
            QSettings().setValue("audio/preferNoiseSuppression", enabled);
            for (auto *web : findChildren<QWebEngineView *>()) configureMicrophone(web->page(), enabled);
        });
        for (bool enable : {true, false}) {
            audio->addAction(enable ? "Start noise-suppressed microphone" : "Stop noise-suppressed microphone",
                             this, [this, enable]{
                QProcess proc;
                proc.start("systemctl", {"--user", enable ? "start" : "stop", "pajee-teams-microphone.service"});
                if (!proc.waitForFinished(5000) || proc.exitCode() != 0)
                    QMessageBox::warning(this, "Microphone", "The microphone service could not complete the request.");
            });
        }
        auto *context = new QMenu(this);
        context->addAction(showApp);
        context->addAction(preview);
        context->addAction(stopSharing);
        context->addMenu(audio);
        context->addAction(browser);
        context->addSeparator();
        context->addAction(quit);
        tray.setContextMenu(context);
        tray.setToolTip("Pajee Teams · " + account);
        connect(&tray, &QSystemTrayIcon::activated, this, [this](auto reason){
            if (reason == QSystemTrayIcon::Trigger) activate();
        });
        connect(&tray, &QSystemTrayIcon::messageClicked, this, [this]{
            activate();
            if (notification && notificationActive) notification->click();
        });
        tray.show();
        profile.setNotificationPresenter([this](std::unique_ptr<QWebEngineNotification> event){
            if (!teamsOrigin(event->origin())) return;
            if (notification) notification->close();
            notification = std::move(event);
            notificationActive = true;
            connect(notification.get(), &QWebEngineNotification::closed, this, [this]{
                notificationActive = false;
            });
            notification->show();
            tray.showMessage(this->account + " · " + notification->title(), notification->message(), windowIcon());
        });
        connect(&profile, &QWebEngineProfile::downloadRequested, this, [this](QWebEngineDownloadRequest *item){
            const auto directory = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
            const auto path = QFileDialog::getSaveFileName(this, "Save Teams download",
                QDir(directory).filePath(QFileInfo(item->suggestedFileName()).fileName()));
            if (path.isEmpty()) { item->cancel(); return; }
            const QFileInfo file(path);
            item->setDownloadDirectory(file.absolutePath());
            item->setDownloadFileName(file.fileName());
            item->accept();
        });
        connect(qApp, &QApplication::aboutToQuit, this, [this]{
            QSettings().setValue("window/geometry", saveGeometry());
        });
    }

    ~TeamsWindow() override { profile.setNotificationPresenter({}); }

public slots:
    bool Open(const QString &address)
    {
        const QUrl url(address, QUrl::StrictMode);
        if (!teamsOrigin(url)) return false;
        activate();
        if (view->url().isEmpty()) view->load(url);
        else if (url != home) {
            auto *meeting = popup();
            meeting->load(url);
        }
        return true;
    }

protected:
    void closeEvent(QCloseEvent *event) override
    {
        if (keepOpen->isChecked() && QSystemTrayIcon::isSystemTrayAvailable()) {
            hide();
            event->ignore();
        } else {
            event->accept();
            qApp->quit();
        }
    }

private:
    void activate()
    {
        if (isMinimized()) showNormal();
        show();
        raise();
        activateWindow();
    }

    QWebEngineView *popup()
    {
        auto *window = new QMainWindow(this, Qt::Window);
        window->setAttribute(Qt::WA_DeleteOnClose);
        auto *web = createView(window);
        window->setCentralWidget(web);
        window->resize(920, 700);
        window->show();
        connect(web->page(), &QWebEnginePage::windowCloseRequested, window, &QWidget::close);
        return web;
    }

    QWebEngineView *createView(QMainWindow *window)
    {
        auto *web = new QWebEngineView(window);
        auto *page = new WebPage(&profile, web);
        const bool wayland = QGuiApplication::platformName().startsWith("wayland") || qEnvironmentVariable("XDG_SESSION_TYPE") == "wayland";
        if (wayland && !QSettings().value("sharing/useQtPicker",false).toBool()) {
            auto *capture = new PortalShare(page, teamsOrigin);
            new SharePreview(window, capture);
        }
        prepareDiagnostics(page);
        configureMicrophone(page, QSettings().value("audio/preferNoiseSuppression", true).toBool());
        web->setPage(page);
        // Show the real origin in browser-controlled UI, including sign-in and popups.
        auto updateTitle = [this, web, window]{
            const bool teams = teamsOrigin(web->url());
            window->setWindowTitle((teams ? web->title() : web->url().host()) + " — Pajee Teams · " + account);
        };
        connect(web, &QWebEngineView::urlChanged, window, updateTitle);
        connect(web, &QWebEngineView::titleChanged, window, updateTitle);
        connect(page, &QWebEnginePage::webAuthUxRequested, window, [window](QWebEngineWebAuthUxRequest *request){
            showPasskeyRequest(window, request);
        });
        connect(page, &QWebEnginePage::newWindowRequested, this, [this](QWebEngineNewWindowRequest &req){
            const QUrl url = req.requestedUrl();
            if (url.isEmpty() || url == QUrl("about:blank") || url.scheme() == "https")
                req.openIn(popup()->page());
        });
        // A selection authorizes one matching follow-up from the same trusted page.
        struct Selection { QUrl origin; QDeadlineTimer expires{0}; bool audio = false; };
        auto selection = std::make_shared<Selection>();
        connect(page, &QWebEnginePage::loadStarted, window, [selection]{ selection->origin.clear(); });
        connect(page, &QWebEnginePage::permissionRequested, window, [window, selection, web](QWebEnginePermission request){
            if (!teamsOrigin(request.origin())) { request.deny(); return; }
            using Permission = QWebEnginePermission::PermissionType;
            const auto kind = request.permissionType();
            if (kind == Permission::MediaAudioVideoCapture && request.origin().host() == home.host()) {
                request.grant();
                return;
            }
            if (kind == Permission::DesktopVideoCapture || kind == Permission::DesktopAudioVideoCapture) {
                const auto origin = request.origin().adjusted(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment);
                const auto current = web->url().adjusted(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment);
                if (selection->origin == origin && current == origin && !selection->expires.hasExpired()) {
                    selection->origin.clear();
                    if (kind == Permission::DesktopVideoCapture || selection->audio) request.grant();
                    else if (QMessageBox::question(window, "Share system audio", "Teams also requested system audio. Share it with this source?",
                        QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) request.grant();
                    else request.deny();
                    return;
                }
            }
            const auto name = QMetaEnum::fromType<QWebEnginePermission::PermissionType>().valueToKey(int(request.permissionType()));
            const QString question = QString("Allow %1 to use %2?").arg(request.origin().host(), QString::fromLatin1(name));
            if (QMessageBox::question(window, "Teams permission", question,
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) request.grant();
            else request.deny();
        });
        connect(page, &QWebEnginePage::desktopMediaRequested, window, [window, web, selection](const auto &request){
            selection->origin.clear();
            const QUrl origin = web->url().adjusted(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment);
            if (!teamsOrigin(origin)) { request.cancel(); return; }
            auto *picker = new SharePicker(request.screensModel(), request.windowsModel(), origin.host(), window);
            picker->setAttribute(Qt::WA_DeleteOnClose);
            connect(web->page(), &QWebEnginePage::loadStarted, picker, &QDialog::reject);
            connect(picker, &QDialog::finished, window, [picker, request, selection, web, origin](int result){
                const auto index = picker->selected;
                if (result != QDialog::Accepted || !index.isValid() ||
                    origin != web->url().adjusted(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment)) {
                    request.cancel();
                    return;
                }
                selection->origin = origin;
                selection->audio = picker->includeAudio;
                selection->expires = QDeadlineTimer(3000);
                if (index.model() == request.screensModel()) request.selectScreen(index);
                else request.selectWindow(index);
            });
            picker->open();
        });
        connect(page, &QWebEnginePage::fullScreenRequested, window, [window](QWebEngineFullScreenRequest req){
            if (!teamsOrigin(req.origin())) { req.reject(); return; }
            req.accept();
            if (req.toggleOn()) window->showFullScreen(); else window->showNormal();
        });
        return web;
    }

    QWebEngineProfile &profile;
    QString account;
    QWebEngineView *view;
    QSystemTrayIcon tray;
    QAction *keepOpen;
    std::unique_ptr<QWebEngineNotification> notification;
    bool notificationActive = false;
};

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("pajee-teams");
    app.setOrganizationName("Pajee");
    app.setDesktopFileName("pajee-teams");
    app.setApplicationDisplayName("Pajee Teams");
    app.setWindowIcon(QIcon(QCoreApplication::applicationDirPath() + "/pajee-teams.svg"));
    const auto url = app.arguments().value(1, home.toString());
    const auto account = app.arguments().value(2, "primary");
    if (!QRegularExpression("^[a-z0-9][a-z0-9-]{0,31}$").match(account).hasMatch()) return 2;
    const auto endpoint = account == "primary" ? service : service+".a"+QString::fromLatin1(account.toUtf8().toHex());
    if (!teamsOrigin(QUrl(url, QUrl::StrictMode))) return 2;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return 3;
    if (!bus.registerService(endpoint)) {
        QDBusInterface running(endpoint, "/Teams", service, bus);
        QDBusReply<bool> reply = running.call("Open", url);
        return reply.isValid() && reply.value() ? 0 : 3;
    }
    QWebEngineProfile profile(account=="primary" ? QString("Teams") : "Account-"+account);
    profile.settings()->setAttribute(QWebEngineSettings::ScreenCaptureEnabled, true);
    profile.settings()->setAttribute(QWebEngineSettings::FullScreenSupportEnabled, true);
    profile.settings()->setUnknownUrlSchemePolicy(QWebEngineSettings::DisallowUnknownUrlSchemes);
    TeamsWindow window(profile, account);
    if (!bus.registerObject("/Teams", &window, QDBusConnection::ExportAllSlots)) return 3;
    window.Open(url);
    return app.exec();
}
#include "desktop.moc"
