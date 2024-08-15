#include "FileList.hpp"
#include <QDir>
#include <QDebug>
#include <QCheckBox>
#include <QFileInfo>
#include <QVBoxLayout>
#include <QListWidget>

namespace
{

enum ItemRole
{
    FilePathRole = Qt::UserRole,
};

}

FileList::FileList(QWidget* parent)
    : QDockWidget(tr("Files"), parent)
{
    const auto holder = new QWidget;
    setWidget(holder);
    const auto layout = new QVBoxLayout;
    holder->setLayout(layout);
    linkPerImageControlsCB_ = new QCheckBox("&Link per-image controls");
    linkPerImageControlsCB_->setToolTip(tr("If checked, per-image controls will affect all the files simultaneously"));
    layout->addWidget(linkPerImageControlsCB_);
    list_ = new QListWidget;
    layout->addWidget(list_);

    connect(list_, &QListWidget::itemSelectionChanged, this, &FileList::onItemSelected);
    connect(list_, &QListWidget::itemClicked, this, &FileList::onItemClicked);
    connect(list_, &QListWidget::itemChanged, this,
            [this](QListWidgetItem* item) { emit fileChanged(item->data(FilePathRole).toString()); });
}

bool FileList::perImageControlsLinked() const
{
        return linkPerImageControlsCB_->isChecked();
}

bool FileList::isChecked(QString const& filename) const
{
    for(int row = 0; row < list_->count(); ++row)
    {
        const auto item = list_->item(row);
        if(item->data(FilePathRole).toString() != filename)
            continue;
        return item->checkState() == Qt::Checked;
    }
    return false;
}

void FileList::addFiles(QStringList const& files)
{
    for(const auto& file : files)
    {
        const auto item = new QListWidgetItem(QFileInfo(file).fileName());
        item->setData(FilePathRole, file);
        item->setCheckState(Qt::Checked);
        list_->addItem(item);
    }
}

void FileList::onItemClicked(QListWidgetItem*const item)
{
        emit fileClicked(item->data(FilePathRole).toString());
}

void FileList::onItemSelected()
{
    const auto filename = currentFilePath();
    if(!filename.isEmpty())
        emit fileSelected(currentFilePath());
}

int FileList::currentItemRow() const
{
    const auto currItem = list_->currentItem();
    for(int row = 0; row < list_->count(); ++row)
        if(list_->item(row) == currItem)
            return row;
    return -1;
}

QString FileList::currentFilePath() const
{
    const auto items = list_->selectedItems();
    if(items.isEmpty()) return {};
    return items[0]->data(FilePathRole).toString();
}

QStringList FileList::filePaths() const
{
    QStringList files;
    for(int row = 0; row < list_->count(); ++row)
        files.push_back(list_->item(row)->data(FilePathRole).toString());
    return files;
}
