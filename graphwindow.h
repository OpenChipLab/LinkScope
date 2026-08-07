#ifndef GRAPHWINDOW_H
#define GRAPHWINDOW_H

#include <QWidget>
#include <vartype.h>
#include <qtimer.h>
#include <qcustomplot.h>

namespace Ui {
class GraphWindow;
}

class GraphWindow : public QWidget
{
    Q_OBJECT

public:
    explicit GraphWindow(QWidget *parent = nullptr);
    ~GraphWindow();
    void setVarList(QList<VarInfo> *list);
    void setChosenIndex(int varIndex);

signals:
    void exportRequested();//导出CSV按钮点击，由主窗口响应

private slots:
    void onTrig();
    void on_btn_help_clicked();
    void on_bt_rescale_clicked();
    void on_bt_clear_clicked();
    void on_bt_export_clicked();
    void onPlotMouseMove(QMouseEvent *event);
    void onRealtimeToggled(bool checked);

private:
    Ui::GraphWindow *ui;
    QList<VarInfo> *varList; //变量列表指针，需外部设置
    QTimer *trigTimer; //定时器用于触发图像更新
    int chosenVarIndex=-1; //当前选中的变量在列表中的索引（未选中时-1）
    QCPItemTracer *tracer; //鼠标悬停时用于查看选中变量值的光标
    QCPItemText *tooltipLabel; //鼠标靠近曲线时在鼠标旁显示变量名和值的浮动标签
    int tooltipVarIndex=-1; //当前浮动标签对应的变量索引（-1=无）
    QList<int> lastSize; //每个变量上次同步到曲线的采样点数（用于增量同步）
    QList<bool> lastEnable; //每个变量上次同步时的绘图使能状态（用于检测样式变化是否需要重绘）
    QList<QColor> lastColor; //每个变量上次同步时的线色（用于检测样式变化是否需要重绘）
    int lastVarCount=0; //上次同步时的变量总数（用于检测变量增删）
    int lastChosenVarIndex=-1; //上次同步时选中的变量索引（用于检测选中变化是否需要重绘）
    bool tracerDirty=false; //鼠标移动后标记需要重绘以刷新查看值光标/悬浮标签
    double endTime(); //计算当前所有变量的最大时间戳（秒）
    void followEnd(); //实时模式下将时间轴平移到末端，保持当前视图宽度
};

#endif // GRAPHWINDOW_H
