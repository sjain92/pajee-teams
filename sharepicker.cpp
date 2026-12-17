#include "sharepicker.h"
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QListView>
#include <QVBoxLayout>

SharePicker::SharePicker(QAbstractItemModel *screens, QAbstractItemModel *windows,
                         const QString &host, QWidget *parent) : QDialog(parent)
{
    setWindowTitle("Share with " + host);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(new QLabel("Select a screen or window to share.", this));
    auto *audio = new QCheckBox("Allow system audio if requested by Teams", this);
    connect(audio, &QCheckBox::toggled, this, [this](bool on){ includeAudio = on; });
    auto addSources = [&](QAbstractItemModel *model, const QString &label) {
        auto *heading = new QLabel(label, this);
        auto *list = new QListView(this);
        list->setModel(model);
        list->setEditTriggers(QAbstractItemView::NoEditTriggers);
        list->setAccessibleName(label);
        layout->addWidget(heading);
        layout->addWidget(list);
        auto visibility = [=] {
            const bool any = model->rowCount() > 0;
            heading->setVisible(any);
            list->setVisible(any);
        };
        connect(model, &QAbstractItemModel::rowsInserted, this, visibility);
        connect(model, &QAbstractItemModel::rowsRemoved, this, visibility);
        connect(model, &QAbstractItemModel::modelReset, this, visibility);
        visibility();
        auto choose = [this](const QModelIndex &index) {
            if (isVisible() && index.isValid()) { selected = index; accept(); }
        };
        connect(list, &QListView::clicked, this, choose);
        connect(list, &QListView::activated, this, choose);
    };
    addSources(screens, "Screens");
    addSources(windows, "Windows");
    layout->addWidget(audio);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}
