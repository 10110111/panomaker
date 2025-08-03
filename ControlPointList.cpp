#include "ControlPointList.hpp"
#include <cmath>
#include <QDebug>
#include <QVBoxLayout>
#include <QListWidget>
#include <QPushButton>

namespace
{

enum ItemRole
{
    XCoordRole = Qt::UserRole,
    YCoordRole = Qt::UserRole,
};

void setItemData(QListWidgetItem& item, QPointF const& point, const int rowNum)
{
    auto str = QString("%1. ").arg(rowNum+1);
    if(!std::isnan(point.x()) && !std::isnan(point.y()))
    {
        str += QString("(%2, %3)").arg(point.x(), 0, 'f', 2)
                                  .arg(point.y(), 0, 'f', 2);
    }
    item.setData(Qt::DisplayRole, str);
    item.setData(XCoordRole, point.x());
    item.setData(YCoordRole, point.y());
}

}

ControlPointList::ControlPointList(QWidget* parent)
    : QDockWidget(tr("Control Points"), parent)
{
    const auto holder = new QWidget;
    setWidget(holder);
    const auto layout = new QVBoxLayout;
    holder->setLayout(layout);
    list_ = new QListWidget;
    layout->addWidget(list_);
    newPointButton_ = new QPushButton("&New point");
    layout->addWidget(newPointButton_);
    applyButton_ = new QPushButton("Opti&mize!");
    applyButton_->setDisabled(true);
    layout->addWidget(applyButton_);

    connect(list_, &QListWidget::itemSelectionChanged, this, &ControlPointList::onItemSelected);
    connect(list_, &QListWidget::itemClicked, this, &ControlPointList::onItemClicked);
    connect(newPointButton_, &QPushButton::clicked, this, &ControlPointList::needNewPoint);
    connect(applyButton_, &QPushButton::clicked, this, &ControlPointList::needToApply);
}

void ControlPointList::setPoints(std::vector<QPointF> const& points, const bool selectLast)
{
    const int current = currentItemRow();
    list_->clear();
    for(unsigned n = 0; n < points.size(); ++n)
    {
        const auto& point = points[n];
        const auto item = new QListWidgetItem();
        setItemData(*item, point, n);
        list_->addItem(item);
    }
    list_->setCurrentRow(selectLast || current < 0 ? points.size() - 1 : current);
    applyButton_->setDisabled(points.empty());
}

std::vector<QPointF> ControlPointList::points() const
{
    std::vector<QPointF> points;
    for(int row = 0; row < list_->count(); ++row)
    {
        points.emplace_back(list_->item(row)->data(XCoordRole).toDouble(),
                            list_->item(row)->data(YCoordRole).toDouble());
    }
    return points;
}

void ControlPointList::setCurrentPointPos(QPointF const& pos)
{
    const auto currItem = list_->currentItem();
    if(!currItem) return;
    setItemData(*currItem, pos, currentItemRow());
    emit currentPointPosChanged(currentItemRow(), pos);
}

int ControlPointList::currentItemRow() const
{
    const auto currItem = list_->currentItem();
    for(int row = 0; row < list_->count(); ++row)
        if(list_->item(row) == currItem)
            return row;
    return -1;
}

void ControlPointList::onItemClicked(QListWidgetItem*)
{
    emit currentControlPointChanged();
}

void ControlPointList::onItemSelected()
{
    emit currentControlPointChanged();
}
