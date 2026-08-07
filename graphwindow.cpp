#include "graphwindow.h"
#include "ui_graphwindow.h"
#include <QMessageBox>
#include <QSignalBlocker>

GraphWindow::GraphWindow(QWidget *parent) :
    QWidget(parent),
    ui(new Ui::GraphWindow)
{
    ui->setupUi(this);

    //配置QCustomPlot原生交互：滚轮缩放+左键拖动平移
    ui->plot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom);
    ui->plot->axisRect()->setRangeDrag(Qt::Horizontal | Qt::Vertical);
    ui->plot->axisRect()->setRangeZoom(Qt::Horizontal | Qt::Vertical);

    //轴标签与时间轴刻度（键为秒，显示为 分:秒.毫秒）
    ui->plot->xAxis->setLabel("时间");
    ui->plot->yAxis->setLabel("数值");
    QSharedPointer<QCPAxisTickerTime> timeTicker(new QCPAxisTickerTime);
    timeTicker->setTimeFormat("%m:%s.%z");
    ui->plot->xAxis->setTicker(timeTicker);

    //背景与网格样式
    ui->plot->setBackground(QBrush(Qt::white));
    ui->plot->xAxis->grid()->setPen(QPen(QColor(184,184,184),1,Qt::DotLine));
    ui->plot->yAxis->grid()->setPen(QPen(QColor(184,184,184),1,Qt::DotLine));

    //左上角图例：显示线色与变量名的对应关系
    ui->plot->legend->setVisible(true);
    ui->plot->legend->setBrush(QBrush(QColor(255,255,255,220))); //半透明白底，不遮挡曲线
    ui->plot->legend->setBorderPen(QPen(QColor(180,180,180)));
    ui->plot->axisRect()->insetLayout()->setInsetAlignment(0, Qt::AlignLeft|Qt::AlignTop);

    //创建查看值光标（鼠标悬停时跟随选中变量曲线，仅显示小圆点标记，不再绘制全图水平/垂直虚线）
    tracer=new QCPItemTracer(ui->plot);
    tracer->setStyle(QCPItemTracer::tsCircle);
    tracer->setPen(QPen(QColor(120,120,120),2,Qt::SolidLine));
    tracer->setBrush(QColor(120,120,120));
    tracer->setInterpolating(true);
    tracer->setVisible(false);

    //创建悬浮值标签（鼠标靠近曲线时在鼠标旁显示变量名和值）
    tooltipLabel=new QCPItemText(ui->plot);
    tooltipLabel->setLayer("overlay"); //置于最顶层图层，避免被曲线遮挡
    tooltipLabel->position->setType(QCPItemPosition::ptAbsolute); //像素坐标定位
    tooltipLabel->setPositionAlignment(Qt::AlignLeft|Qt::AlignBottom); //标签左下角对齐锚点
    tooltipLabel->setBrush(QBrush(QColor(255,255,225,220))); //浅黄半透明背景
    tooltipLabel->setPen(QPen(QColor(180,180,180))); //浅灰边框
    tooltipLabel->setFont(QFont(font().family(),9));
    tooltipLabel->setPadding(QMargins(4,2,4,2));
    tooltipLabel->setVisible(false);

    //初始坐标轴范围（实时模式下时间轴会自动跟随末端，宽度可由滚轮缩放调整）
    ui->plot->xAxis->setRange(0,10);//时间轴从0开始，避免负时间刻度
    ui->plot->yAxis->setRange(-100,100);

    //定时触发图像刷新
    trigTimer=new QTimer(this);
    trigTimer->setInterval(30); //30ms绘制一帧图像
    trigTimer->start();
    connect(trigTimer,SIGNAL(timeout()),this,SLOT(onTrig()));

    //鼠标移动 -> 查看值光标跟随
    connect(ui->plot,&QCustomPlot::mouseMove,this,&GraphWindow::onPlotMouseMove);
    //实时更新切换
    connect(ui->cb_update,&QCheckBox::toggled,this,&GraphWindow::onRealtimeToggled);

    //滚轮缩放/拖动平移后钳制时间轴范围：左侧不低于0（不出现负时间），右侧不超过数据末端（无数据区不再继续扩展）。
    //实时模式下由 onTrig 管理范围（已保证左侧≥0且右侧跟随数据末端），此处跳过以免干扰自动跟随与缩放宽度。
    connect(ui->plot->xAxis, QOverload<const QCPRange&>::of(&QCPAxis::rangeChanged), this, [this](const QCPRange &newRange){
        if(ui->cb_update->isChecked())
            return;
        QCPRange r=newRange;
        double lo=0.0;
        double hi=endTime();
        double size=r.size();
        if(hi<=lo)
        {
            //暂无数据：仅限制左侧不为负
            if(r.lower<lo)
            {
                r.lower=lo;
                r.upper=lo+size;
            }
        }
        else if(size>=hi-lo)
        {
            //缩放宽度超过数据跨度：钳制到数据区间，避免两侧出现空白
            r.lower=lo;
            r.upper=hi;
        }
        else
        {
            //平移以保留缩放宽度，但整体保持在数据范围内
            if(r.lower<lo)
            {
                r.lower=lo;
                r.upper=lo+size;
            }
            if(r.upper>hi)
            {
                r.upper=hi;
                r.lower=hi-size;
            }
        }
        if(r.lower!=newRange.lower || r.upper!=newRange.upper)
        {
            QSignalBlocker blocker(ui->plot->xAxis); //阻断信号，避免 setRange 再次触发 rangeChanged 形成递归
            ui->plot->xAxis->setRange(r);
        }
    });
}

GraphWindow::~GraphWindow()
{
    delete trigTimer;
    delete ui;
}

//定时器槽函数，同步数据并触发重绘
void GraphWindow::onTrig()
{
    if(!varList)
        return;

    //检测变量增删：数量变化时重建曲线结构并重置同步状态
    bool varCountChanged=(varList->size()!=lastVarCount);
    if(varCountChanged)
    {
        while(ui->plot->graphCount()<varList->size())
            ui->plot->addGraph();
        while(ui->plot->graphCount()>varList->size())
            ui->plot->removeGraph(ui->plot->graphCount()-1);
        lastSize.fill(0,varList->size()); //重置后下文增量循环会重新填入全部数据
        lastEnable.fill(false,varList->size());
        lastColor.fill(QColor(),varList->size());
        lastVarCount=varList->size();
    }

    //判断是否需要重绘：仅在有数据/样式/选中/实时跟随/光标移动等变化时重绘，
    //避免大数据量下静止视图（如点击“适应视图”后）被30ms定时器反复全量重绘导致界面卡死
    bool needReplot=varCountChanged || (chosenVarIndex!=lastChosenVarIndex) || ui->cb_update->isChecked() || tracerDirty;
    lastChosenVarIndex=chosenVarIndex;

    //增量同步采样点数据并设置曲线样式
    for(int i=0;i<varList->size();i++)
    {
        VarInfo &var=(*varList)[i];
        QCPGraph *g=ui->plot->graph(i);
        int newSize=var.samples.size();
        if(newSize<lastSize.at(i)) //采样点被清空（重连/重置）
        {
            g->setData(QVector<double>(),QVector<double>());
            needReplot=true;
        }
        else //仅追加新增的采样点
        {
            for(int s=lastSize.at(i);s<newSize;s++)
                g->addData(var.samples.at(s).timestamp/1000000.0,var.samples.at(s).value);
            if(newSize>lastSize.at(i))
                needReplot=true;
        }
        lastSize[i]=newSize;

        //样式变化检测（绘图使能/线色）：变化时需要重绘
        if(var.enableScope!=lastEnable.at(i) || var.lineColor!=lastColor.at(i))
            needReplot=true;
        lastEnable[i]=var.enableScope;
        lastColor[i]=var.lineColor;

        g->setPen(QPen(var.lineColor,i==chosenVarIndex?4:2)); //选中变量加粗
        g->setVisible(var.enableScope);
        g->setName(var.name); //图例文字
        if(var.enableScope) g->addToLegend(); else g->removeFromLegend(); //仅绘图变量进入图例
    }

    //实时更新：保持时间轴末端可见，宽度沿用当前视图（保留滚轮缩放结果）
    if(ui->cb_update->isChecked())
    {
        double curEnd=endTime();
        double w=ui->plot->xAxis->range().size();
        if(w<=0)
            w=10.0;
        double lower=curEnd-w;
        if(lower<0)//数据时长不足一个视图宽度时，钳制在0开始，避免负时间刻度
            lower=0;
        ui->plot->xAxis->setRange(lower,qMax(curEnd,lower+w));
    }

    //更新选中变量的变量名、当前值
    if(chosenVarIndex>=0 && chosenVarIndex<varList->size() && varList->at(chosenVarIndex).samples.size()>=2)
    {
        const VarInfo *chosenVar=&varList->at(chosenVarIndex);
        ui->lab_name->setText("变量名:"+chosenVar->name);
        ui->lab_curval->setText(QString("当前值:%1").arg(chosenVar->samples.last().value));
    }
    else
    {
        ui->lab_name->setText("");
        ui->lab_curval->setText("");
    }

    if(needReplot)
    {
        ui->plot->replot(QCustomPlot::rpQueuedReplot);
        tracerDirty=false;
    }
}

//鼠标移动：查看值光标跟随鼠标x位置，显示选中变量在该时刻的插值；悬浮标签显示最近曲线的变量名和值
void GraphWindow::onPlotMouseMove(QMouseEvent *event)
{
    //标记需要重绘：光标/悬浮标签随鼠标移动需刷新，由onTrig在下一帧统一重绘（避免在此处高频replot）
    tracerDirty=true;

    //选中变量tracer光标逻辑
    if(chosenVarIndex>=0 && chosenVarIndex<varList->size() && varList->at(chosenVarIndex).samples.size()>=2)
    {
        tracer->setGraph(ui->plot->graph(chosenVarIndex));
        tracer->setGraphKey(ui->plot->xAxis->pixelToCoord(event->pos().x()));
        tracer->updatePosition();
        tracer->setVisible(true);
        ui->lab_lookval->setText(QString("查看值:%1").arg(tracer->position->value()));
    }
    else
    {
        tracer->setVisible(false);
        ui->lab_lookval->setText("");
    }

    //悬浮标签逻辑：检测鼠标最近的可见曲线，在鼠标旁显示变量名和值
    if(!varList)
    {
        tooltipLabel->setVisible(false);
        return;
    }

    double minDist=15.0; //像素阈值，鼠标距曲线15px内触发
    int nearestIdx=-1;
    QPointF mousePos=event->pos();

    for(int i=0;i<varList->size();i++)
    {
        if(!varList->at(i).enableScope) continue; //跳过不可见变量
        QCPGraph *g=ui->plot->graph(i);
        if(!g || g->data()->size()<2) continue;

        QVariant details;
        double dist=g->selectTest(mousePos,false,&details);
        if(dist>=0 && dist<minDist)
        {
            minDist=dist;
            nearestIdx=i;
        }
    }

    if(nearestIdx>=0)
    {
        QCPGraph *g=ui->plot->graph(nearestIdx);
        //获取鼠标x位置对应的曲线值（找最近数据点）
        double key=ui->plot->xAxis->pixelToCoord(mousePos.x());
        QCPGraphDataContainer::const_iterator it=g->data()->findBegin(key,false);
        double val=0;
        if(it!=g->data()->constEnd())
            val=it->value;

        //设置标签文本
        tooltipLabel->setText(QString("%1: %2").arg(varList->at(nearestIdx).name).arg(val));

        //标签位置：默认鼠标右上方偏移
        int offsetX=15, offsetY=-15;
        //靠右边缘时标签移到鼠标左侧
        if(mousePos.x()+150>ui->plot->width())
            offsetX=-15;
        //靠上边缘时标签移到鼠标下方
        if(mousePos.y()-30<0)
            offsetY=15;

        tooltipLabel->position->setPixelPosition(QPointF(mousePos.x()+offsetX,mousePos.y()+offsetY));
        tooltipLabel->setVisible(true);
        tooltipVarIndex=nearestIdx;
    }
    else
    {
        tooltipLabel->setVisible(false);
        tooltipVarIndex=-1;
    }
}

//实时更新切换：开启时跳到末端
void GraphWindow::onRealtimeToggled(bool checked)
{
    if(checked)
        followEnd();
}

//将时间轴平移到末端，保持当前视图宽度
void GraphWindow::followEnd()
{
    double curEnd=endTime();
    double w=ui->plot->xAxis->range().size();
    if(w<=0)
        w=10.0;
    double lower=curEnd-w;
    if(lower<0)//数据时长不足一个视图宽度时，钳制在0开始，避免负时间刻度
        lower=0;
    ui->plot->xAxis->setRange(lower,qMax(curEnd,lower+w));
    ui->plot->replot(QCustomPlot::rpQueuedReplot);
}

//适应视图：自动调整坐标范围以显示全部数据
void GraphWindow::on_bt_rescale_clicked()
{
    ui->plot->rescaleAxes();
    ui->plot->replot(QCustomPlot::rpQueuedReplot);
}

//清空轨迹：清空所有变量的采样点并复位同步状态
void GraphWindow::on_bt_clear_clicked()
{
    if(!varList)
        return;
    for(int i=0;i<varList->size();i++)
        (*varList)[i].samples.clear();
    lastSize.fill(0,varList->size());
    for(int i=0;i<ui->plot->graphCount();i++)
        ui->plot->graph(i)->setData(QVector<double>(),QVector<double>());
    ui->plot->replot(QCustomPlot::rpQueuedReplot);
}

//导出CSV：转发给主窗口处理
void GraphWindow::on_bt_export_clicked()
{
    emit exportRequested();
}

//用于外部设置变量列表
void GraphWindow::setVarList(QList<VarInfo> *list)
{
    varList=list;
}

//用于外部设置选中的变量
void GraphWindow::setChosenIndex(int varIndex)
{
    chosenVarIndex=varIndex;
    if(chosenVarIndex>=0 && chosenVarIndex<varList->size())
        tracer->setGraph(ui->plot->graph(chosenVarIndex));
    else
        tracer->setVisible(false);
}

//计算当前所有变量的最大时间戳（秒）
double GraphWindow::endTime()
{
    if(!varList)
        return 0;
    double total=0;
    for(int i=0;i<varList->size();i++)
        if(varList->at(i).samples.size()>0 && varList->at(i).samples.last().timestamp/1000000.0>total)
            total=varList->at(i).samples.last().timestamp/1000000.0;
    return total;
}

//点击按钮时弹出说明界面
void GraphWindow::on_btn_help_clicked()
{
    QString str="操作说明\n"
                "1.滚轮：以鼠标位置为中心缩放图像（水平/竖直均可）\n"
                "2.左键拖动：平移图像（水平/竖直均可）\n"
                "3.移动鼠标：查看选中变量曲线在当前时刻的值（主界面单击变量名可选中变量）\n"
                "4.实时更新：勾选后自动保持时间轴在末端，跟随最新数据";
    QMessageBox box;
    box.setWindowTitle("绘图界面说明");
    box.setText(str);
    box.exec();
}
