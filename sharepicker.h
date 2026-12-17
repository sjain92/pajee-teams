#pragma once
#include <QDialog>
#include <QPersistentModelIndex>
class QAbstractItemModel;

class SharePicker : public QDialog {
public:
    SharePicker(QAbstractItemModel *screens, QAbstractItemModel *windows,
                const QString &host, QWidget *parent);
    QPersistentModelIndex selected;
    bool includeAudio = false;
};
