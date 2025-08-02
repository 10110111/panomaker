#pragma once

#include <vector>
#include <utility>
#include <QDockWidget>

class QPushButton;
class QListWidget;
class QListWidgetItem;
class ControlPointList : public QDockWidget
{
    Q_OBJECT
public:
    ControlPointList(QWidget* parent = nullptr);
    void setPoints(std::vector<QPointF> const& points);
    std::vector<QPointF> points() const;
    void setCurrentPointPos(QPointF const& pos);
signals:
    void needNewPoint();
    void needToApply();
    void currentPointPosChanged(int currentIndex, QPointF const&);
private:
    int currentItemRow() const;
    void onItemClicked(QListWidgetItem* item);
    void onItemSelected();
    void addNewPoint();
private:
    QListWidget* list_ = nullptr;
    QPushButton* applyButton_ = nullptr;
    QPushButton* newPointButton_ = nullptr;
};
