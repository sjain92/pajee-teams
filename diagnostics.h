#pragma once
#include <QList>
class QWebEngineView;
class QWebEnginePage;
class QWidget;
void prepareDiagnostics(QWebEnginePage *page);
void showDiagnostics(QWidget *parent, const QList<QWebEngineView *> &views);

void configureMicrophone(QWebEnginePage *page, bool enabled);
