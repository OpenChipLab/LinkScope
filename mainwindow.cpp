#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QCompleter>
#include <QSortFilterProxyModel>
#include <QLineEdit>
#include <QStyledItemDelegate>
#include <QShortcut>
#include <QToolButton>
#include <QFileInfo>
#include <QFile>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QVBoxLayout>

//默认图线颜色列表，添加变量时按顺序循环取色
static const QList<QColor> defaultLineColors={
    QColor("#e6194B"),//红
    QColor("#3cb44b"),//绿
    QColor("#4363d8"),//蓝
    QColor("#f58231"),//橙
    QColor("#911eb4"),//紫
    QColor("#42d4f4"),//青
    QColor("#f032e6"),//品红
    QColor("#bfef45"),//黄绿
    QColor("#fabed4"),//粉
    QColor("#469990"),//深青
    QColor("#dcbeff"),//淡紫
    QColor("#9A6324"),//棕
    QColor("#fffac8"),//淡黄
    QColor("#800000"),//暗红
    QColor("#aaffc3"),//薄荷绿
    QColor("#808000"),//橄榄
    QColor("#ffd8b1"),//杏色
    QColor("#000075"),//深蓝
    QColor("#a9a9a9"),//灰
    QColor("#000000"),//黑
};

//获取下一个默认图线颜色
static QColor getNextDefaultLineColor(int varCount)
{
    if(defaultLineColors.isEmpty())
        return QColor(Qt::black);
    return defaultLineColors.at(varCount%defaultLineColors.size());
}

//表格占位提示文本
static const QString varNamePlaceholder=QStringLiteral("＋ 输入变量名后回车添加");
static const QString editValuePlaceholder=QStringLiteral("双击写入新值");

//按颜色亮度选择对比文字颜色（用于色块上的文字）
static QBrush contrastTextBrush(const QColor &c)
{
    qreal lum=0.299*c.redF()+0.587*c.greenF()+0.114*c.blueF();
    return QBrush(lum>0.6?QColor(Qt::black):QColor(Qt::white));
}

//编辑占位单元格时自动清空编辑器，避免用户手动删除占位文本
class PlaceholderClearDelegate : public QStyledItemDelegate
{
public:
    PlaceholderClearDelegate(const QString &placeholder,QObject *parent=nullptr)
        :QStyledItemDelegate(parent),ph(placeholder){}
    void setEditorData(QWidget *editor,const QModelIndex &index) const override
    {
        if(index.data(Qt::DisplayRole).toString()==ph)
        {
            QLineEdit *le=qobject_cast<QLineEdit*>(editor);
            if(le)
            {
                le->clear();
                return;
            }
        }
        QStyledItemDelegate::setEditorData(editor,index);
    }
private:
    QString ph;
};

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    setWindowTitle("LinkScope");

    setStylesheet();//设置全局样式表

    //变量页：表格+底部工具栏容器
    QWidget *varTab=new QWidget(this);
    QVBoxLayout *varTabLayout=new QVBoxLayout(varTab);
    varTabLayout->setContentsMargins(0,0,0,0);
    varTabLayout->addWidget(ui->tb_var);
    QHBoxLayout *varToolLayout=new QHBoxLayout();
    QPushButton *bt_add_var=new QPushButton("添加变量");
    bt_add_var->setToolTip("在表格末尾的占位行输入变量名，回车添加");
    connect(bt_add_var,&QPushButton::clicked,this,[this](){
        ui->tabWidget->setCurrentIndex(0);
        int row=tableModel->rowCount()-1;
        if(row>=0)
        {
            QModelIndex idx=tableModel->index(row,0);
            ui->tb_var->setCurrentIndex(idx);
            ui->tb_var->edit(idx);
        }
    });
    QToolButton *bt_del_var=new QToolButton();
    bt_del_var->setDefaultAction(ui->action_del_var);
    QToolButton *bt_del_all=new QToolButton();
    bt_del_all->setDefaultAction(ui->action_del_all);
    QToolButton *bt_export=new QToolButton();
    bt_export->setDefaultAction(ui->action_export);
    varToolLayout->addWidget(bt_add_var);
    varToolLayout->addWidget(bt_del_var);
    varToolLayout->addWidget(bt_del_all);
    varToolLayout->addStretch();
    varToolLayout->addWidget(bt_export);
    varTabLayout->addLayout(varToolLayout);

    //Tab页顺序：变量→选择→绘图→日志，符合"选变量→看波形→查日志"的工作流
    ui->tabWidget->addTab(varTab,QString::fromUtf8("变量"));

    listWindow=new ListWindow();//创建选择窗口
    connect(listWindow,SIGNAL(add2Edit(const QString &)),this,SLOT(slotOnVarAdd2Edit(const QString &)));
    connect(listWindow,SIGNAL(add2List(const QString &)),this,SLOT(slotOnVarAdd2List(const QString &)));
    ui->tabWidget->addTab(listWindow,QString::fromUtf8("选择"));

    graph=new GraphWindow();//创建绘图窗口
    graph->setVarList(&varList);
    ui->tabWidget->addTab(graph,QString::fromUtf8("绘图"));
    connect(graph,&GraphWindow::exportRequested,this,&MainWindow::on_action_export_triggered);//绘图页导出CSV按钮

    logWindow=new LogWindow();//创建日志窗口
    ui->tabWidget->addTab(logWindow,QString::fromUtf8("日志"));

    //窗口菜单切换到对应标签页
    connect(ui->action_show_var,&QAction::triggered,this,[=]{ui->tabWidget->setCurrentIndex(0);});
    connect(ui->action_show_selector,&QAction::triggered,this,[=]{ui->tabWidget->setCurrentIndex(1);});
    connect(ui->action_show_graph,&QAction::triggered,this,[=]{ui->tabWidget->setCurrentIndex(2);});
    connect(ui->action_show_log,&QAction::triggered,this,[=]{ui->tabWidget->setCurrentIndex(3);});
    //标签页切换时同步菜单勾选状态
    connect(ui->tabWidget,&QTabWidget::currentChanged,this,&MainWindow::slotTabChanged);

    //固定显示底部控制区菜单切换
    connect(ui->action_pin_bottom,&QAction::toggled,this,[this](bool checked){
        bottomPinned=checked;
        slotTabChanged(ui->tabWidget->currentIndex());
    });

    //快捷键：F5连接/断开，Ctrl+R复位并运行
    new QShortcut(QKeySequence(Qt::Key_F5),this,[this]{on_bt_conn_clicked();});
    new QShortcut(QKeySequence("Ctrl+R"),this,[this]{if(ui->bt_reset->isEnabled()) on_bt_reset_clicked();});
    //在按钮提示中补充快捷键说明
    ui->bt_conn->setToolTip(ui->bt_conn->toolTip() + " (F5)");
    ui->bt_reset->setToolTip(ui->bt_reset->toolTip() + " (Ctrl+R)");

    stampTimer=new QElapsedTimer();//创建并运行时间戳定时器
    stampTimer->start();

    watchTimer=new QTimer(this);//创建watch定时器
    watchTimer->setInterval(0);
    watchTimer->stop();
    connect(watchTimer,SIGNAL(timeout()),this,SLOT(slotWatchTimerTrig()));

    tableTimer=new QTimer(this);//创建表格刷新定时器
    tableTimer->setInterval(200);
    tableTimer->stop();
    connect(tableTimer,SIGNAL(timeout()),this,SLOT(slotTableTimerTrig()));

    logTimer=new QTimer(this);//创建日志监视定时器
    logTimer->setInterval(100);
    logTimer->stop();
    connect(logTimer,SIGNAL(timeout()),this,SLOT(slotLogTimerTrig()));

    autosaveTimer=new QTimer(this);//创建自动保存定时器
    autosaveTimer->setInterval(5000);//5s自动保存
    autosaveTimer->start();
    connect(autosaveTimer,&QTimer::timeout,this,[=]{saveToFile("autosave.ini");});

    tableModel=new QStandardItemModel(this);//创建并初始化表格
    initTable();

    tablePopMenu=new QMenu(ui->tb_var);//创建表格右键菜单
    tablePopMenu->addAction(ui->action_del_var);
    tablePopMenu->addAction(ui->action_del_all);

    openocd=new OpenOCD();//创建OpenOCD对象并连接错误处理槽
    connect(openocd,&OpenOCD::onErrorOccur,this,&MainWindow::slotOnConnErrorOccur,Qt::QueuedConnection);

    serialocd=new SerialOCD();//创建SerialOCD对象并连接错误处理槽
    connect(serialocd,&SerialOCD::onErrorOccur,this,&MainWindow::slotOnConnErrorOccur,Qt::QueuedConnection);

    gdb=new GDBProcess();//创建并启动GDB
    gdb->setTempSymbolFileName("tmp");//设定临时符号文件名
    gdb->start();//启动gdb进程

    loadConfFileList();//从openocd文件夹中读取配置文件列表
    loadGlobalConf();//加载软件全局配置
    loadFromFile("autosave.ini");//加载自动保存的工程配置
    refreshSerialPorts();//启动时自动填充串口列表

    watchTimer->setInterval(1000/configWindowParam.sampleFreq);

    updateConnStateLabel(false);//初始化连接状态标签与窗口标题

    QTimer::singleShot(100,this,&MainWindow::checkOpenocdProcess);//窗口加载完成后检查是否有正在运行的openocd进程
}

MainWindow::~MainWindow()
{
    if(connected)//若处于连接状态则断开连接
    {
        gdb->disconnectFromRemote();
        gdb->unloadSymbolFile();
        if(ui->rb_openocd->isChecked())
            openocd->stop();
        else if(ui->rb_serialocd->isChecked())
            serialocd->stopConnect();
    }
    gdb->stop();//结束gdb进程
    delete ui;
    delete tableModel;
    delete tablePopMenu;
    delete openocd;
    delete gdb;
    delete stampTimer;
    delete watchTimer;
    delete tableTimer;
    delete logTimer;
}

//按键事件，监听DEL键按下，用于删除单个变量
void MainWindow::keyPressEvent(QKeyEvent *event)
{
    if(event->key()==Qt::Key_Delete)//判定是DEL键
    {
        if(ui->tb_var->currentIndex().column()==0)//确定已选中某个变量的变量名
        {
            int index=ui->tb_var->currentIndex().row();//获取所选变量的下标
            if(index<varList.size())
            {
                QMessageBox msgBox;
                msgBox.setWindowTitle("提示");
                msgBox.setText("确认要删除变量 "+varList.at(index).name+" 吗？");
                msgBox.setStandardButtons(QMessageBox::Yes|QMessageBox::No);
                if(msgBox.exec()==QMessageBox::Yes)//用户确认后移除变量并重绘表格
                {
                    varList.removeAt(index);
                    redrawTable();

                    if(connected)//若正在连接状态则向gdb发送新的变量列表
                        updateGDBList();
                }
            }
        }
    }
}

//窗口关闭事件，处理软件退出
void MainWindow::closeEvent(QCloseEvent *event)
{
    Q_UNUSED(event);
    saveGlobalConf();//保存软件全局设置
}

//表格被编辑，添加变量或修改变量值
void MainWindow::slotTableEdit(QModelIndex topleft, QModelIndex bottomright)
{
    Q_UNUSED(bottomright);
    if(topleft.column()==0 && topleft.row()==varList.size())//若编辑的是最后一行的变量名，进行变量添加
    {
        QString name=tableModel->item(topleft.row(),0)->text();
        if(name.isEmpty()||name==varNamePlaceholder)//内容为空或未修改占位文本，恢复占位提示
        {
            tableModel->blockSignals(true);
            QStandardItem *item=tableModel->item(topleft.row(),0);
            item->setText(varNamePlaceholder);
            item->setForeground(QBrush(QColor(160,160,160)));
            tableModel->blockSignals(false);
            return;
        }
        VarInfo var;//创建一个默认配置的变量并添加到列表
        var.name=name;
        var.rawValue="";
        var.enableScope=true;
        var.lineColor=getNextDefaultLineColor(varList.size());//按默认颜色顺序取色
        varList.append(var);

        redrawTable();//重绘表格

        if(connected)//若正在连接状态则向gdb发送新的变量列表
            updateGDBList();
    }
    else if(topleft.column()==2 && topleft.row()!=varList.size())//若编辑的是第二列，表示需进行变量值修改
    {
        QStandardItem *item=tableModel->item(topleft.row(),2);
        QString valueStr=item->text();
        if(!connected)
        {
            statusBar()->showMessage("未连接目标，无法写入变量值",3000);
        }
        else if(!valueStr.isEmpty() && valueStr!=editValuePlaceholder)
        {
            QString name=varList.at(topleft.row()).name;
            gdb->setVarValue(name,valueStr.toDouble());//向gdb发送命令写入变量值
        }
        //恢复占位提示
        tableModel->blockSignals(true);
        item->setText(editValuePlaceholder);
        item->setForeground(QBrush(QColor(160,160,160)));
        tableModel->blockSignals(false);
    }
}

//watch定时器触发，进行一次变量查看
void MainWindow::slotWatchTimerTrig()
{
    if(!connected)//已断开连接则不再采样，避免阻塞主线程
        return;
    if(isWatchProcessing)//若上次查看还未完成则直接退出
        return;
    if(!gdb->isRunning())//GDB进程已退出，停止采样
    {
        watchTimer->stop();
        tableTimer->stop();
        if(logTimer->isActive())
            logTimer->stop();
        connected=false;
        ui->bt_conn->setText("连接目标");
        ui->bt_conn->setEnabled(true);
        ui->bt_reset->setEnabled(false);
        ui->rb_openocd->setEnabled(true);
        ui->rb_serialocd->setEnabled(true);
        updateConnStateLabel(false);
        QMessageBox::warning(this,"连接断开","GDB进程异常退出，连接已断开。");
        return;
    }
    isWatchProcessing=true;

    qint64 timestamp=stampTimer->nsecsElapsed()/1000;//获取时间戳
    QString rawDisplay=gdb->runCmd("display\r\n");//获取gdb查看得到的原始值
    for(int index=0;index<varList.size();index++)//依次进行每个变量的匹配
    {
        varList[index].rawValue=gdb->captureValueFromDisplay(rawDisplay,varList.at(index).name);//进行正则匹配，截取出变量值部分
        SamplePoint sample;
        if(gdb->getDoubleFromDisplayValue(varList[index].rawValue,sample.value))//尝试转换为double，生成采样点并写入采样点列表
        {
            sample.timestamp=timestamp;
            varList[index].samples.append(sample);
        }
    }

    isWatchProcessing=false;
}

//表格刷新定时器触发，刷新各变量当前值
void MainWindow::slotTableTimerTrig()
{
    for(int index=0;index<varList.size();index++)//遍历每个变量
    {
        QStandardItem *item=tableModel->item(index,1);
        if(item->text()!=varList[index].rawValue)//若列表中数据与当前显示的不同，表示变量发生变化
        {
            item->setText(varList[index].rawValue);//设置新值
            item->setBackground(QBrush(QColor("#99CCFF")));//设置单元格背景为淡蓝色
        }
        else
        {
            item->setBackground(QBrush(QColor(Qt::white)));//若不发生变化则设置单元格背景为白色
        }
    }
}

//日志监视定时器触发，获取并解析日志信息
void MainWindow::slotLogTimerTrig()
{
    const QString cmd="print/u logQueue.size>0?(logQueue.size--,logQueue.startPos=(logQueue.startPos+1)%logQueue.maxSize,*logQueue.buf[logQueue.startPos]@logQueue.lenBuf[logQueue.startPos]):{0}\r\n";
    QString raw=gdb->runCmd(cmd);//命令GDB从下位机出队一条日志
    QList<uint> numList=gdb->getUintArrayFromDisplay(raw);//从日志中解析缓冲区数组内容
    if(numList.size()>1)
    {
        char attr=numList.at(0);//日志属性字符
        QStringList logList;//将缓冲区数组数据拆分成几个字符串
        logList<<""<<""<<""<<"";
        for(int pos=1,strNum=0; pos<numList.size() && strNum<logList.size(); pos++)
        {
            if(numList[pos]==0)
                strNum++;
            else
                logList[strNum].append(QChar(numList[pos]));
        }
        logWindow->addLog(attr,logList[0],logList[1],logList[2].toULongLong(),logList[3]);//向日志窗口添加一条日志
    }
}

//选择器窗口添加到编辑框槽函数
void MainWindow::slotOnVarAdd2Edit(const QString &name)
{
    tableModel->disconnect(this,SLOT(slotTableEdit(QModelIndex,QModelIndex)));//断开信号连接，否则填入编辑框时会直接添加到列表
    tableModel->item(tableModel->rowCount()-1,0)->setText(name);
    connect(tableModel,SIGNAL(dataChanged(QModelIndex,QModelIndex)),this,SLOT(slotTableEdit(QModelIndex,QModelIndex)));//恢复信号连接
}

//选择器窗口添加到列表槽函数
void MainWindow::slotOnVarAdd2List(const QString &name)
{
    if(name.isEmpty())
        return;
    //检查是否已存在同名变量，避免重复添加
    for(int i=0;i<varList.size();i++)
    {
        if(varList.at(i).name==name)
            return;
    }
    VarInfo var;
    var.name=name;
    var.rawValue="";
    var.enableScope=true;
    var.lineColor=getNextDefaultLineColor(varList.size());
    varList.append(var);

    redrawTable();

    if(connected)
        updateGDBList();
}

//发生连接错误时的槽函数
void MainWindow::slotOnConnErrorOccur(const QString &info)
{
    if(connErrorShown)//已有错误弹窗显示中，避免通信持续超时导致弹窗堆积卡死界面
        return;
    connErrorShown=true;
    if(connected)
        setConnState(false);
    QMessageBox::information(this,"连接错误",info);
}

//连接按钮点击，触发连接状态切换
void MainWindow::on_bt_conn_clicked()
{
    if(!connected && !axfChosen)//用户未选择axf文件就点击连接按钮
    {
        QMessageBox msgBox;
        msgBox.setWindowTitle("警告");
        msgBox.setText("还未选择符号文件，连接后仅能使用绝对地址查看变量，是否继续连接？");
        msgBox.setStandardButtons(QMessageBox::Ok | QMessageBox::Cancel);
        if(msgBox.exec()!=QMessageBox::Ok)
            return;
    }
    setConnState(!connected);//切换连接状态
}

//设置连接状态（参数true表示进行连接，false表示断开连接）
void MainWindow::setConnState(bool connect)
{
    if(connect)//进行连接
    {
        ui->bt_conn->setEnabled(false);//先禁用连接按钮，防止多次点击

        bool ocdStartSuccess=false;

        if(ui->rb_openocd->isChecked())//选择的是OpenOCD模式
        {
            if(!ui->cb_ext_openocd->isChecked())//使用内置openocd进程
            {
                //校验下拉框中的文本是否为列表中的有效项
                if(ui->cb_interface->findText(ui->cb_interface->currentText())<0)
                {
                    QMessageBox::warning(this,"连接错误","调试器类型无效，请从列表中选择有效的配置文件。");
                    ui->bt_conn->setEnabled(true);
                    return;
                }
                if(ui->cb_target->findText(ui->cb_target->currentText())<0)
                {
                    QMessageBox::warning(this,"连接错误","目标芯片无效，请从列表中选择有效的配置文件。");
                    ui->bt_conn->setEnabled(true);
                    return;
                }
                openocd->start(ui->cb_interface->currentText(),ui->cb_target->currentText(),configWindowParam.ocdParam,configWindowParam.gdbPort);//运行openocd进程进行目标连接
                sleep(500);//等待500ms
                if(openocd->isRunning())
                    ocdStartSuccess=true;
            }
            else//使用外部openocd
            {
                ocdStartSuccess=true;
            }
        }
        else if(ui->rb_serialocd->isChecked())//选择的是串口模式
        {
            if(!ui->cb_com->currentText().isEmpty())
            {
                serialocd->startConnect(SerialParam{
                    ui->cb_com->currentText(),
                    configWindowParam.baudrate,
                    configWindowParam.databits,
                    configWindowParam.stopbits,
                    configWindowParam.parity},
                    configWindowParam.gdbPort);//启动SerialOCD
                sleep(500);
                if(serialocd->isRunning())
                    ocdStartSuccess=true;
            }
            else
            {
                QMessageBox::information(this,"连接错误","请先选择串口号");
            }
        }

        if(ocdStartSuccess)//若ocd成功启动
        {
            foreach(QString cmd, configWindowParam.gdbParam.split(';'))//执行用户设定的指令
                if(cmd.length()>0)
                    gdb->runCmd(cmd+"\r\n");
            gdb->loadSymbolFile(ui->txt_axf_path->text());//设置gdb符号文件
            gdb->connectToRemote(QString("localhost:%1").arg(configWindowParam.gdbPort));//连接gdb到ocd
            updateGDBList();//向gdb发送变量列表

            for(int i=0;i<varList.size();i++)//清空变量列表历史采样点数据
                varList[i].samples.clear();

            stampTimer->restart();//开启时间戳计时
            watchTimer->start();//开启定时查看变量值
            tableTimer->start();//开启表格定时刷新

            if(ui->cb_log->isChecked())//开启日志监视定时器
                logTimer->start();
            logWindow->clearLog();//清空日志列表

            ui->bt_conn->setText("断开连接");
            ui->bt_reset->setEnabled(true);//使能复位按钮
            ui->rb_openocd->setEnabled(false);//失能连接方式选择
            ui->rb_serialocd->setEnabled(false);

            connected=true;//更新连接标志
            connErrorShown=false;//重置错误弹窗标志

            //更新连接状态文字标签与窗口标题
            QString connInfo;
            if(ui->rb_openocd->isChecked())
                connInfo=QString("%1 @ %2").arg(ui->cb_interface->currentText().replace(".cfg","")).arg(ui->cb_target->currentText().replace(".cfg",""));
            else
                connInfo=ui->cb_com->currentText();
            updateConnStateLabel(true,connInfo);

            //弹出连接成功提示
            if(ui->rb_openocd->isChecked())
            {
                QString interfaceName=ui->cb_interface->currentText().replace(".cfg","");
                QString targetName=ui->cb_target->currentText().replace(".cfg","");
                QMessageBox::information(this,"连接成功",
                    QString("已通过 %1 调试器成功连接至 %2").arg(interfaceName).arg(targetName));
            }
            else if(ui->rb_serialocd->isChecked())
            {
                QMessageBox::information(this,"连接成功",
                    QString("已通过串口 %1 成功连接至目标").arg(ui->cb_com->currentText()));
            }
        }
        ui->bt_conn->setEnabled(true);//恢复连接按钮
    }
    else//断开连接
    {
        watchTimer->stop();//停止定时查看和定时刷新表格
        tableTimer->stop();
        if(ui->cb_log->isChecked())//停止日志监视定时器
            logTimer->stop();
        gdb->disconnectFromRemote();//断开gdb
        gdb->unloadSymbolFile();//卸载符号文件
        if(ui->rb_openocd->isChecked() && !ui->cb_ext_openocd->isChecked())//根据连接方式选择结束ocd
            openocd->stop();
        else if(ui->rb_serialocd->isChecked())
            serialocd->stopConnect();
        ui->bt_conn->setText("连接目标");
        ui->bt_reset->setEnabled(false);//禁用复位按钮
        ui->rb_openocd->setEnabled(true);//使能连接方式选择
        ui->rb_serialocd->setEnabled(true);
        connected=false;//更新连接标志
        updateConnStateLabel(false);//更新连接状态文字标签与窗口标题
    }
}

//更新连接状态文字标签与窗口标题
void MainWindow::updateConnStateLabel(bool isConnected,const QString &info)
{
    if(isConnected)
    {
        ui->lab_conn_state->setText("已连接: "+info);
        ui->lab_conn_state->setStyleSheet("color: #1a7f37;");
        QString title="LinkScope - "+info;
        if(axfChosen)
            title+=QString(" (%1)").arg(QFileInfo(ui->txt_axf_path->text()).fileName());
        setWindowTitle(title);
    }
    else
    {
        ui->lab_conn_state->setText("未连接");
        ui->lab_conn_state->setStyleSheet("color: #888888;");
        setWindowTitle("LinkScope - 未连接");
    }
}

//延时指定毫秒数，进行子任务循环
void MainWindow::sleep(uint32_t ms)
{
    QTime untilTime=QTime::currentTime().addMSecs(ms);
    while(QTime::currentTime()<untilTime)
        QCoreApplication::processEvents(QEventLoop::AllEvents,100);
}

//读取ocd目录下的配置文件列表，添加到下拉框
void MainWindow::loadConfFileList()
{
    ui->cb_interface->clear();
    ui->cb_target->clear();
    QString baseDir=QCoreApplication::applicationDirPath()+"/openocd/share/openocd/scripts";
    QDir interfaceDir(baseDir+"/interface");
    if(!interfaceDir.exists())
        qDebug()<<"LinkScope: interface config directory not found:"<<interfaceDir.path();
    interfaceDir.setFilter(QDir::Files);
    foreach(QFileInfo fileInfo,interfaceDir.entryInfoList())
        ui->cb_interface->addItem(fileInfo.fileName());
    QDir targetDir(baseDir+"/target");
    if(!targetDir.exists())
        qDebug()<<"LinkScope: target config directory not found:"<<targetDir.path();
    targetDir.setFilter(QDir::Files);
    foreach(QFileInfo fileInfo,targetDir.entryInfoList())
        ui->cb_target->addItem(fileInfo.fileName());

    //为下拉框配置搜索过滤功能
    setupComboBoxSearch(ui->cb_interface);
    setupComboBoxSearch(ui->cb_target);

    //首次使用时默认选中ch347调试器
    int idx=ui->cb_interface->findText("ch347.cfg");
    if(idx>=0)
        ui->cb_interface->setCurrentIndex(idx);
}

//为QComboBox配置可搜索功能，输入文字时自动过滤下拉列表
void MainWindow::setupComboBoxSearch(QComboBox *comboBox)
{
    comboBox->setEditable(true);//允许编辑，启用行编辑框
    comboBox->setInsertPolicy(QComboBox::NoInsert);//禁止将用户输入的文本作为新项插入列表
    comboBox->lineEdit()->setPlaceholderText("搜索...");//设置占位提示文字

    //创建带过滤功能的补全器
    QCompleter *completer=new QCompleter(comboBox);
    QSortFilterProxyModel *proxyModel=new QSortFilterProxyModel(comboBox);
    proxyModel->setSourceModel(comboBox->model());
    completer->setModel(proxyModel);
    completer->setCaseSensitivity(Qt::CaseInsensitive);//不区分大小写
    completer->setCompletionMode(QCompleter::PopupCompletion);//弹出匹配列表
    completer->setFilterMode(Qt::MatchContains);//包含匹配，而非仅前缀匹配
    comboBox->setCompleter(completer);

    //用户输入时更新过滤模型（过滤时不区分大小写）
    connect(comboBox->lineEdit(),&QLineEdit::textChanged,[=](const QString &text){
        proxyModel->setFilterCaseSensitivity(Qt::CaseInsensitive);
        proxyModel->setFilterFixedString(text);
    });
    //选中项变更时重置过滤，显示全部项
    connect(comboBox,QOverload<int>::of(&QComboBox::currentIndexChanged),[=](){
        proxyModel->invalidate();
    });
}

//设置axf文件按钮点击，弹出文件选框，读取用户选择的路径
void MainWindow::on_bt_set_axf_clicked()
{
    QFileDialog *fileDialog = new QFileDialog(this);//弹出文件选择框
    fileDialog->setWindowTitle(QStringLiteral("选中文件"));
    fileDialog->setDirectory(".");
    fileDialog->setNameFilters(QStringList()<<tr("AXF/ELF File (*.axf *.elf)")<<tr("所有文件 (*)"));//设置文件过滤器
    fileDialog->setFileMode(QFileDialog::ExistingFile);
    fileDialog->setViewMode(QFileDialog::Detail);
    if(fileDialog->exec())
    {
        QStringList fileList=fileDialog->selectedFiles();
        QString fileName=fileList.at(0);
        QFileInfo info(fileName);
        ui->txt_axf_path->setText(info.filePath());
        axfChosen=true;
        listWindow->loadNewAxfFile(info.filePath());
    }
}

//初始化表格
void MainWindow::initTable()
{
    redrawTable();
    connect(tableModel,SIGNAL(dataChanged(QModelIndex,QModelIndex)),this,SLOT(slotTableEdit(QModelIndex,QModelIndex)));
    ui->tb_var->setModel(tableModel);//绑定表格model
    ui->tb_var->horizontalHeader()->setMinimumSectionSize(150);//设置最小列宽150
    //占位单元格进入编辑时自动清空编辑器
    ui->tb_var->setItemDelegateForColumn(0,new PlaceholderClearDelegate(varNamePlaceholder,ui->tb_var));
    ui->tb_var->setItemDelegateForColumn(2,new PlaceholderClearDelegate(editValuePlaceholder,ui->tb_var));
}

//重绘表格，设置表头并添加各变量信息
void MainWindow::redrawTable()
{
    QByteArray horiHeaderState=ui->tb_var->horizontalHeader()->saveState();//读出列宽数据

    tableModel->clear();
    tableModel->setColumnCount(5);//设置表格为5列
    tableModel->setHeaderData(0,Qt::Horizontal,"变量名");//设置表头
    tableModel->setHeaderData(1,Qt::Horizontal,"当前值");
    tableModel->setHeaderData(2,Qt::Horizontal,"修改变量");
    tableModel->setHeaderData(3,Qt::Horizontal,"显示图像");
    tableModel->setHeaderData(4,Qt::Horizontal,"图线颜色");

    for(int i=0;i<varList.size();i++)//依次添加各变量信息
    {
        tableModel->setItem(i,0,new QStandardItem(varList.at(i).name));
        tableModel->setItem(i,1,new QStandardItem(varList.at(i).rawValue.isEmpty()?QString("—"):varList.at(i).rawValue));
        QStandardItem *editItem=new QStandardItem(editValuePlaceholder);
        editItem->setForeground(QBrush(QColor(160,160,160)));
        tableModel->setItem(i,2,editItem);
        QStandardItem *checkItem=new QStandardItem();
        checkItem->setCheckable(true);
        checkItem->setCheckState(varList.at(i).enableScope?Qt::Checked:Qt::Unchecked);
        tableModel->setItem(i,3,checkItem);
        QColor lineColor=varList.at(i).lineColor;
        QStandardItem *colorItem=new QStandardItem(lineColor.name());
        colorItem->setBackground(QBrush(lineColor));//色块预览
        colorItem->setForeground(contrastTextBrush(lineColor));//按亮度选择文字颜色
        tableModel->setItem(i,4,colorItem);
        tableModel->item(i,0)->setCheckable(true);//第一列加复选框，用于批量选择
        tableModel->item(i,0)->setCheckState(Qt::Unchecked);
        tableModel->item(i,0)->setFlags(Qt::ItemIsEnabled|Qt::ItemIsUserCheckable);
        tableModel->item(i,1)->setFlags(Qt::ItemIsEnabled);
        tableModel->item(i,4)->setFlags(Qt::ItemIsEnabled);
    }
    int lastRow=varList.size();
    QStandardItem *addItem=new QStandardItem(varNamePlaceholder);//末尾添加占位行，用于用户添加变量
    addItem->setForeground(QBrush(QColor(160,160,160)));
    tableModel->setItem(lastRow,0,addItem);

    ui->tb_var->horizontalHeader()->restoreState(horiHeaderState);//恢复列宽数据
    ui->tb_var->resizeColumnToContents(0);//根据第一列内容自动调整列宽
}

//更新GDB的display列表
void MainWindow::updateGDBList()
{
    QStringList nameList;
    for(int index=0;index<varList.size();index++)
        nameList<<varList.at(index).name;
    gdb->setDisplayList(nameList);
}

//保存配置到指定路径的文件
void MainWindow::saveToFile(const QString &filename)
{
    QSettings settings(filename,QSettings::IniFormat);
    // Qt6: QSettings 默认使用 UTF-8，setIniCodec 已移除

    settings.beginGroup("Global");//写入全局配置
    settings.setValue("HoriHeader",ui->tb_var->horizontalHeader()->saveState());
    settings.setValue("OpenocdMode",ui->rb_openocd->isChecked());
    settings.setValue("SerialocdMode",ui->rb_serialocd->isChecked());
    settings.setValue("Interface",ui->cb_interface->currentText());
    settings.setValue("Target",ui->cb_target->currentText());
    settings.setValue("AxfChosen",axfChosen);
    settings.setValue("AxfPath",ui->txt_axf_path->text());
    settings.setValue("LogEnabled",ui->cb_log->isChecked());
    settings.setValue("VarNum",varList.size());
    settings.endGroup();
    settings.beginGroup("ConfigWindow");//写入配置窗口数据
    settings.setValue("BaudRate",configWindowParam.baudrate);
    settings.setValue("Databits",configWindowParam.databits);
    settings.setValue("Stopbits",configWindowParam.stopbits);
    settings.setValue("Parity",configWindowParam.parity);
    settings.setValue("SampleFreq",configWindowParam.sampleFreq);
    settings.setValue("GdbPort",configWindowParam.gdbPort);
    settings.setValue("GdbParam",configWindowParam.gdbParam);
    settings.setValue("OcdParam",configWindowParam.ocdParam);
    settings.endGroup();

    for(int index=0;index<varList.size();index++)//写入每个变量的配置信息（不会写入采样点数据）
    {
        const VarInfo *varInfo=&varList.at(index);
        settings.beginGroup(QString("VarInfo%1").arg(index));
        settings.setValue("Name",varInfo->name);
        settings.setValue("EnableScope",varInfo->enableScope);
        settings.setValue("LineColor",varInfo->lineColor.name());
        settings.endGroup();
    }
}

//从指定路径的文件中读取配置
void MainWindow::loadFromFile(const QString &filename)
{
    QSettings settings(filename,QSettings::IniFormat);
    // Qt6: QSettings 默认使用 UTF-8，setIniCodec 已移除

    settings.beginGroup("Global");//读取全局配置
    if(settings.contains("HoriHeader"))
        ui->tb_var->horizontalHeader()->restoreState(settings.value("HoriHeader").toByteArray());
    ui->rb_openocd->setChecked(settings.value("OpenocdMode",true).toBool());
    ui->rb_serialocd->setChecked(settings.value("SerialocdMode",false).toBool());
    ui->cb_interface->setCurrentText(settings.value("Interface","ch347.cfg").toString());
    ui->cb_target->setCurrentText(settings.value("Target").toString());
    axfChosen=settings.value("AxfChosen",false).toBool();
    ui->txt_axf_path->setText(settings.value("AxfPath").toString());
    ui->cb_log->setChecked(settings.value("LogEnabled",false).toBool());
    int varNum=settings.value("VarNum").toInt();    
    settings.endGroup();
    settings.beginGroup("ConfigWindow");//读取配置窗口数据
    configWindowParam.baudrate=settings.value("BaudRate",115200).toInt();
    configWindowParam.databits=(QSerialPort::DataBits)settings.value("Databits",8).toInt();
    configWindowParam.stopbits=(QSerialPort::StopBits)settings.value("Stopbits",1).toInt();
    configWindowParam.parity=(QSerialPort::Parity)settings.value("Parity",0).toInt();
    configWindowParam.sampleFreq=settings.value("SampleFreq",100).toInt();
    configWindowParam.gdbPort=settings.value("GdbPort",3333).toInt();
    configWindowParam.gdbParam=settings.value("GdbParam","").toString();
    configWindowParam.ocdParam=settings.value("OcdParam","").toString();
    settings.endGroup();

    varList.clear();
    for(int index=0;index<varNum;index++)//依次读取各变量配置
    {
        VarInfo varInfo;
        settings.beginGroup(QString("VarInfo%1").arg(index));
        varInfo.name=settings.value("Name").toString();
        varInfo.enableScope=settings.value("EnableScope").toBool();
        varInfo.lineColor=QColor(settings.value("LineColor").toString());
        settings.endGroup();
        varList.append(varInfo);
    }

    redrawTable();//重绘表格

    if(axfChosen)//刷新选择窗口
        listWindow->loadNewAxfFile(ui->txt_axf_path->text());
}

//导出变量采样数据到指定CSV文件中
bool MainWindow::exportCSV(const QString &filename)
{
    QFile file(filename);
    if(!file.open(QFile::WriteOnly))
        return false;
    QTextStream outStream(&file);//使用流方式输出

    int maxSampleNum=0;
    for(int i=0;i<varList.size();i++)//计算最大采样点数
        if(varList.at(i).samples.size()>maxSampleNum)
            maxSampleNum=varList.at(i).samples.size();

    for(int index=0;index<varList.size();index++)//写入表头
        outStream<<"Timestamp,"<<varList.at(index).name<<',';
    outStream<<'\n';

    for(int row=0;row<maxSampleNum;row++)//依次写入各变量的采样数据
    {
        for(int index=0;index<varList.size();index++)
        {
            const VarInfo &varInfo=varList.at(index);
            if(row<varInfo.samples.size())
                outStream<<varInfo.samples.at(row).timestamp<<','<<varInfo.samples.at(row).value<<',';
            else
                outStream<<",,";
        }
        outStream<<'\n';
    }

    return true;
}

//读取全局配置
void MainWindow::loadGlobalConf()
{
    QSettings settings("conf.ini",QSettings::IniFormat);
    // Qt6: QSettings 默认使用 UTF-8，setIniCodec 已移除

    //恢复活动标签页索引
    int activeTab=0;
    if(settings.contains("ActiveTab"))
    {
        activeTab=settings.value("ActiveTab",0).toInt();
        //兼容旧版3-Tab配置：旧0=绘图→新2, 旧1=选择→新1, 旧2=日志→新3
        if(!settings.contains("ActiveTabV2"))
        {
            int oldTab=activeTab;
            if(oldTab==0) activeTab=2;//绘图
            else if(oldTab==1) activeTab=1;//选择
            else if(oldTab==2) activeTab=3;//日志
        }
    }
    else
    {
        //兼容更早的布尔键配置：映射到新Tab索引（变量0/选择1/绘图2/日志3）
        if(settings.value("GraphWindowOpen",true).toBool()) activeTab=2;
        else if(settings.value("ListWindowOpen",true).toBool()) activeTab=1;
        else if(settings.value("LogWindowOpen",true).toBool()) activeTab=3;
        else activeTab=0;//默认显示变量Tab
    }
    if(activeTab>=0 && activeTab<ui->tabWidget->count())
        ui->tabWidget->setCurrentIndex(activeTab);
    bottomPinned=settings.value("BottomPinned",false).toBool();//恢复底部控制区固定状态
    ui->action_pin_bottom->setChecked(bottomPinned);
    slotTabChanged(ui->tabWidget->currentIndex());//初始化菜单勾选状态
}

//保存全局配置
void MainWindow::saveGlobalConf()
{
    QSettings settings("conf.ini",QSettings::IniFormat);
    // Qt6: QSettings 默认使用 UTF-8，setIniCodec 已移除

    settings.setValue("ActiveTab",ui->tabWidget->currentIndex());
    settings.setValue("ActiveTabV2",true);//标记4-Tab版本，用于加载时兼容旧值
    settings.setValue("BottomPinned",bottomPinned);//保存底部控制区固定状态
}

//复位按钮点击，向gdb发送复位指令
void MainWindow::on_bt_reset_clicked()
{
    if(connected)
        gdb->runCmd("monitor reset\r\n");
}

//表格单击事件
void MainWindow::on_tb_var_clicked(const QModelIndex &index)
{
    if(index.column()==3&&index.row()<varList.size())//在第3列上，表示用户切换了绘图使能状态
    {
        varList[index.row()].enableScope=(tableModel->item(index.row(),index.column())->checkState()==Qt::Checked);
    }

    if(index.column()==4&&index.row()<varList.size())//在第4列上，表示用户要修改图线颜色
    {
        QStandardItem *item=tableModel->item(index.row(),index.column());
        QColorDialog colorDialog(this);//弹出颜色选择框，请求用户选择颜色
        colorDialog.setWindowTitle("请选择颜色");
        colorDialog.setCurrentColor(varList[index.row()].lineColor);
        if(colorDialog.exec()==QColorDialog::Accepted)//用户确定了颜色选择
        {
            QColor color=colorDialog.selectedColor();//获取用户选择的颜色
            varList[index.row()].lineColor=color;//更新变量列表中的颜色
            item->setBackground(QBrush(color));//更新色块
            item->setForeground(contrastTextBrush(color));//按亮度选择文字颜色
            item->setText(color.name());//更新表格文本
        }
    }

    if(index.column()==0&&index.row()<varList.size())//在变量名列，表示用户选中了该变量
    {
        graph->setChosenIndex(index.row());//设置绘图界面关注该变量
    }
    else //若点击其他列则取消选择
    {
        graph->setChosenIndex(-1);
    }
}

//表格右键菜单槽函数
void MainWindow::on_tb_var_customContextMenuRequested(const QPoint &pos)
{
    QModelIndex index=ui->tb_var->indexAt(pos);//获取所点击的单元格索引
    if(index.column()==0 && index.row()<varList.size())
    {
        tablePopMenu->exec(QCursor::pos());//弹出右键菜单
    }
}

//保存配置菜单点击
void MainWindow::on_action_save_triggered()
{
    //弹出文件选择框
    QFileDialog *fileDialog = new QFileDialog(this);
    fileDialog->setWindowTitle(QStringLiteral("选中文件"));
    fileDialog->setDirectory(".");
    fileDialog->setNameFilter(tr("Ini File (*.ini)"));
    fileDialog->setFileMode(QFileDialog::AnyFile);
    fileDialog->setViewMode(QFileDialog::Detail);
    if(fileDialog->exec())//等待用户选择文件
    {
        QStringList fileList=fileDialog->selectedFiles();
        QString fileName=fileList.at(0);
        if(!fileName.endsWith(".ini"))//若用户输入的文件名不以ini结尾则加上后缀
            fileName.append(".ini");
        QFileInfo file(fileName);//判断是否已经存在文件，若存在则弹出覆盖警告框
        if(file.exists())
        {
            QMessageBox messageBox(QMessageBox::NoIcon,"警告", "文件已存在，是否覆盖？",QMessageBox::Yes | QMessageBox::No, NULL);
            if(messageBox.exec()!=QMessageBox::Yes)
                return;
        }
        saveToFile(fileName);//将配置写入文件
    }
}

//导入配置菜单点击
void MainWindow::on_action_load_triggered()
{
    //弹出文件选择框
    QFileDialog *fileDialog = new QFileDialog(this);
    fileDialog->setWindowTitle(QStringLiteral("选中文件"));
    fileDialog->setDirectory(".");
    fileDialog->setNameFilter(tr("Ini File (*.ini)"));
    fileDialog->setFileMode(QFileDialog::ExistingFile);
    fileDialog->setViewMode(QFileDialog::Detail);
    if(fileDialog->exec())//等待用户选择文件
    {
        QStringList fileList=fileDialog->selectedFiles();
        QString fileName=fileList.at(0);
        loadFromFile(fileName);//从文件中读取配置
    }
}

//导出数据菜单点击
void MainWindow::on_action_export_triggered()
{
    //弹出文件选择框
    QFileDialog *fileDialog = new QFileDialog(this);
    fileDialog->setWindowTitle(QStringLiteral("选中文件"));
    fileDialog->setDirectory(".");
    fileDialog->setNameFilter(tr("CSV File (*.csv)"));
    fileDialog->setFileMode(QFileDialog::AnyFile);
    fileDialog->setViewMode(QFileDialog::Detail);
    if(fileDialog->exec())//等待用户选择文件
    {
        QStringList fileList=fileDialog->selectedFiles();
        QString fileName=fileList.at(0);
        if(!fileName.endsWith(".csv"))//若用户输入的文件名不以csv结尾则加上后缀
            fileName.append(".csv");
        QFileInfo file(fileName);//判断是否已经存在文件，若存在则弹出覆盖警告框
        if(file.exists())
        {
            QMessageBox messageBox(QMessageBox::NoIcon,"警告", "文件已存在，是否覆盖？",QMessageBox::Yes | QMessageBox::No, NULL);
            if(messageBox.exec()!=QMessageBox::Yes)
                return;
        }
        if(!exportCSV(fileName))//将数据写入文件
        {
            QMessageBox::information(this,"错误","文件打开失败，请检查文件是否被占用");
        }
    }
}

//关于菜单栏点击
void MainWindow::on_action_about_triggered()
{
    AboutWindow().exec();
}

//帮助菜单栏点击
void MainWindow::on_action_help_triggered()
{
    HelpWindow().exec();
}

//刷新连接配置菜单点击
void MainWindow::on_action_refresh_conf_triggered()
{
    loadConfFileList();
}

//转到主页菜单点击
void MainWindow::on_action_homepage_triggered()
{
    QDesktopServices::openUrl(QUrl("https://gitee.com/skythinker/link-scope"));//打开仓库主页
}

//设置QSS全局样式
void MainWindow::setStylesheet()
{
    QFile qss(":/qss/light-blue.qss");
    if(qss.open(QIODevice::ReadOnly))
        qApp->setStyleSheet(QLatin1String(qss.readAll()));
}

//反馈菜单点击
void MainWindow::on_action_feedback_triggered()
{
    QDesktopServices::openUrl(QUrl("https://support.qq.com/product/378753"));//打开反馈页面
}

//删除选中变量槽函数
void MainWindow::on_action_del_var_triggered()
{
    //删除已勾选的变量（批量）
    QList<int> checkedRows;
    for(int i=0;i<varList.size();i++)
    {
        QStandardItem *item=tableModel->item(i,0);
        if(item && item->checkState()==Qt::Checked)
            checkedRows.prepend(i);//倒序收集，从后往前删避免下标偏移
    }

    if(checkedRows.isEmpty())//没有勾选任何变量时不删除，避免误删当前焦点行
    {
        QMessageBox::information(this,"提示","请先勾选要删除的变量");
        return;
    }

    foreach(int index,checkedRows)
        varList.removeAt(index);
    redrawTable();
    if(connected)
        updateGDBList();
}

//解析版本号字符串（如 "v1.4.0" / "1.4.0"）为数字段列表 {1,4,0}，非法段按0
static QList<int> parseVersion(const QString &s)
{
    QString str=s.trimmed();
    if(str.startsWith('v',Qt::CaseInsensitive))
        str=str.mid(1);
    QList<int> parts;
    foreach(const QString &seg,str.split('.',Qt::SkipEmptyParts))
    {
        bool ok=false;
        int n=seg.toInt(&ok);
        parts.append(ok?n:0);
    }
    if(parts.isEmpty())
        parts.append(0);
    return parts;
}

//返回 v1 是否高于 v2（语义化版本比较，逐段比数字）
static bool isVersionHigher(const QString &v1,const QString &v2)
{
    QList<int> a=parseVersion(v1);
    QList<int> b=parseVersion(v2);
    int n=qMax(a.size(),b.size());
    for(int i=0;i<n;i++)
    {
        int x=i<a.size()?a[i]:0;
        int y=i<b.size()?b[i]:0;
        if(x>y)return true;
        if(x<y)return false;
    }
    return false; //完全相等
}

//检查更新
void MainWindow::checkUpdate()
{
    QNetworkAccessManager *manager=new QNetworkAccessManager;
    connect(manager,&QNetworkAccessManager::finished,
        [=](QNetworkReply *reply){
            if(reply->error()==QNetworkReply::NoError)
            {
                QString raw=reply->readAll();
                //正则匹配 GitHub release 的 tag_name（如 "tag_name":"v1.4.0"）
                QRegExp rxTag("\"tag_name\"\\s*:\\s*\"v?([0-9.]+)\"");
                rxTag.setMinimal(true);
                if(rxTag.indexIn(raw)!=-1)
                {
                    QString tag=rxTag.cap(1);
                    if(!tag.isEmpty())
                    {
                        if(isVersionHigher(tag,APP_VERSION))//远端版本更高
                        {
                            //在 assets 中查找更新包 LinkScope_v*.zip
                            QString downloadUrl;
                            QRegExp rxAssets("\"browser_download_url\"\\s*:\\s*\"([^\"]+)\"");
                            rxAssets.setMinimal(true);
                            int pos=0;
                            while((pos=rxAssets.indexIn(raw,pos))!=-1)
                            {
                                QString url=rxAssets.cap(1);
                                QString name=QUrl(url).fileName();
                                if(name.startsWith("LinkScope_v",Qt::CaseInsensitive)&&name.endsWith(".zip",Qt::CaseInsensitive))
                                {
                                    downloadUrl=url;
                                    break;
                                }
                                pos+=rxAssets.matchedLength();
                            }
                            QMessageBox msgBox;
                            msgBox.setWindowTitle("提示");
                            if(downloadUrl.isEmpty())
                            {
                                msgBox.setText("检查到新版本 V"+tag+"，但未找到自动更新包，是否打开下载页面？");
                            }
                            else
                            {
                                msgBox.setText("检查到新版本 V"+tag+"，是否立即下载并自动更新？");
                            }
                            msgBox.setStandardButtons(QMessageBox::Yes|QMessageBox::No);
                            if(msgBox.exec()==QMessageBox::Yes)
                            {
                                if(downloadUrl.isEmpty())
                                    QDesktopServices::openUrl(QUrl("https://github.com/OpenChipLab/LinkScope/releases"));
                                else
                                    startDownloadUpdate(downloadUrl,tag);
                            }
                        }
                        else
                        {
                            QMessageBox::information(this,"提示","当前已是最新版本");
                        }
                    }
                    else
                    {
                        QMessageBox::warning(this,"错误","解析版本号失败，建议到主页查看");
                    }
                }
                else//正则匹配失败，说明服务器返回的格式有误，无法继续解析
                {
                    QMessageBox::warning(this,"错误","检查失败，建议点击菜单转到主页查看");
                }
            }
            else
            {
                QMessageBox::warning(this,"错误","网络错误，请检查网络");
            }
            reply->deleteLater();
            manager->deleteLater();
        }
    );
    QNetworkRequest request;
    request.setHeader(QNetworkRequest::UserAgentHeader,"LinkScope-Updater");
    request.setUrl(QUrl("https://api.github.com/repos/OpenChipLab/LinkScope/releases/latest"));//发送get请求到GitHub服务器
    manager->get(request);
}

//下载更新包并自动替换重启
void MainWindow::startDownloadUpdate(const QString &url,const QString &version)
{
    QString tempDir=QDir::tempPath();
    QString zipPath=tempDir+"/LinkScope_update.zip";

    QNetworkAccessManager *manager=new QNetworkAccessManager;
    QNetworkRequest request;
    request.setHeader(QNetworkRequest::UserAgentHeader,"LinkScope-Updater");
    request.setUrl(QUrl(url));

    QNetworkReply *reply=manager->get(request);

    QProgressDialog *progress=new QProgressDialog("正在下载新版本 V"+version+"...","取消",0,100,this);
    progress->setWindowTitle("更新");
    progress->setWindowModality(Qt::WindowModal);
    progress->setMinimumDuration(0);
    progress->show();

    connect(progress,&QProgressDialog::canceled,reply,&QNetworkReply::abort);
    connect(reply,&QNetworkReply::downloadProgress,[=](qint64 received,qint64 total){
        if(total>0)
            progress->setValue(static_cast<int>(received*100/total));
    });

    connect(manager,&QNetworkAccessManager::finished,
        [=](QNetworkReply *r){
            progress->close();
            progress->deleteLater();
            if(r->error()==QNetworkReply::NoError)
            {
                //保存下载内容到临时zip
                QFile file(zipPath);
                if(file.open(QIODevice::WriteOnly))
                {
                    file.write(r->readAll());
                    file.close();

                    //生成更新批处理脚本
                    QString appDir=QCoreApplication::applicationDirPath().replace('/','\\');
                    QString batPath=tempDir+"/LinkScope_updater.bat";
                    QFile bat(batPath);
                    if(bat.open(QIODevice::WriteOnly|QIODevice::Text))
                    {
                        //批处理：等待主进程退出 -> 解压覆盖 -> 清理 -> 重启
                        QString script=
                            "@echo off\r\n"
                            "chcp 65001 >nul\r\n"
                            ":wait\r\n"
                            "tasklist /fi \"imagename eq LinkScope.exe\" | find /i \"LinkScope.exe\" >nul && (\r\n"
                            "    timeout /t 1 /nobreak >nul\r\n"
                            "    goto wait\r\n"
                            ")\r\n"
                            "powershell -NoProfile -Command \"Expand-Archive -Force -Path '"+zipPath+"' -DestinationPath '"+appDir+"'\"\r\n"
                            "del \""+zipPath+"\"\r\n"
                            "start \"\" \""+appDir+"\\LinkScope.exe\"\r\n"
                            "del \"%~f0\"\r\n";
                        bat.write(script.toUtf8());
                        bat.close();

                        QMessageBox::information(this,"提示","下载完成，程序将退出并自动更新，请稍候...");
                        QProcess::startDetached(batPath);
                        this->close();
                    }
                    else
                    {
                        QMessageBox::warning(this,"错误","无法创建更新脚本，请手动更新");
                        QDesktopServices::openUrl(QUrl("https://github.com/OpenChipLab/LinkScope/releases"));
                    }
                }
                else
                {
                    QMessageBox::warning(this,"错误","无法保存下载文件，请手动更新");
                    QDesktopServices::openUrl(QUrl("https://github.com/OpenChipLab/LinkScope/releases"));
                }
            }
            else
            {
                QFile::remove(zipPath);
                QMessageBox::warning(this,"错误","下载失败："+r->errorString()+"\n请到GitHub手动下载");
                QDesktopServices::openUrl(QUrl("https://github.com/OpenChipLab/LinkScope/releases"));
            }
            r->deleteLater();
            manager->deleteLater();
        }
    );
}

//检查后台是否存在openocd进程，存在的话询问用户是否关闭
void MainWindow::checkOpenocdProcess()
{
    QProcess listProcess(0);//使用tasklist查找openocd进程
    listProcess.setProgram("tasklist");
    listProcess.setNativeArguments("/fi \"imagename eq openocd.exe\"");
    listProcess.start();
    listProcess.waitForFinished();
    if(listProcess.readAllStandardOutput().contains("openocd.exe"))//后台存在openocd进程
    {
        QMessageBox msgBox;
        msgBox.setWindowTitle("提示");
        msgBox.setText("发现正在运行的OpenOCD进程，可能是由于上次不正常退出导致的，是否强制结束？（若您没有其他正在调试的程序建议结束）");
        msgBox.setStandardButtons(QMessageBox::Yes|QMessageBox::No);
        if(msgBox.exec()==QMessageBox::Yes)
        {
            QProcess killProcess(0);//用taskkill强行结束进程
            killProcess.setProgram("taskkill");
            killProcess.setNativeArguments("/F /IM openocd.exe");
            killProcess.start();
            killProcess.waitForFinished();
        }
    }
}

//检查更新菜单点击
void MainWindow::on_action_checkupdate_triggered()
{
    checkUpdate();
}

//调试器模式选择切换
void MainWindow::on_rb_openocd_toggled(bool checked)
{
    ui->box_openocd->setEnabled(checked);
}

//串口模式选择切换
void MainWindow::on_rb_serialocd_toggled(bool checked)
{
    ui->box_serial->setEnabled(checked);
    if(checked)//切换到串口模式时自动刷新串口列表
        refreshSerialPorts();
}

//刷新串口列表（清空后重新枚举可用串口）
void MainWindow::refreshSerialPorts()
{
    ui->cb_com->clear();
    ui->cb_com->addItems(serialocd->getSerialList());
}

//刷新串口点击
void MainWindow::on_bt_refresh_serial_clicked()
{
    refreshSerialPorts();
}

//日志使能状态切换
void MainWindow::on_cb_log_toggled(bool checked)
{
    if(connected)
    {
        if(checked)
            logTimer->start();
        else
            logTimer->stop();
    }
}

//内外openocd进程切换
void MainWindow::on_cb_ext_openocd_toggled(bool checked)
{
    ui->cb_interface->setEnabled(!checked);
    ui->cb_target->setEnabled(!checked);
}

//高级配置菜单点击
void MainWindow::on_action_config_triggered()
{
    ConfigWindow configWindow;
    configWindow.setParam(configWindowParam);
    if(configWindow.exec()==QDialog::Accepted)
    {
        configWindow.getParam(configWindowParam);
        watchTimer->setInterval(1000/configWindowParam.sampleFreq);
        saveToFile("autosave.ini");
    }
}

//清空查看列表
void MainWindow::on_action_del_all_triggered()
{
    QMessageBox msgBox;
    msgBox.setWindowTitle("提示");
    msgBox.setText("确认要删除所有变量吗？");
    msgBox.setStandardButtons(QMessageBox::Yes|QMessageBox::No);
    msgBox.setDefaultButton(QMessageBox::No);
    if(msgBox.exec()!=QMessageBox::Yes)//用户确认后才清空
        return;

    varList.clear();//删除所有变量
    redrawTable();//重绘表格

    if(connected)//若正在连接状态则向gdb发送新的变量列表
        updateGDBList();
}

//标签页切换时同步菜单勾选状态
void MainWindow::slotTabChanged(int index)
{
    ui->action_show_var->blockSignals(true);
    ui->action_show_graph->blockSignals(true);
    ui->action_show_selector->blockSignals(true);
    ui->action_show_log->blockSignals(true);

    ui->action_show_var->setChecked(index==0);
    ui->action_show_selector->setChecked(index==1);
    ui->action_show_graph->setChecked(index==2);
    ui->action_show_log->setChecked(index==3);

    ui->action_show_var->blockSignals(false);
    ui->action_show_graph->blockSignals(false);
    ui->action_show_selector->blockSignals(false);
    ui->action_show_log->blockSignals(false);

    ui->bottomPanel->setVisible(index!=2 || bottomPinned);//绘图页自动隐藏底部控制区（固定时除外）
}
