#include "listwindow.h"
#include "ui_listwindow.h"

ListWindow::ListWindow(QWidget *parent) :
    QWidget(parent),
    ui(new Ui::ListWindow)
{
    ui->setupUi(this);

    treeModel=new QStandardItemModel(ui->tree);
    ui->tree->setModel(treeModel);

    //双击变量直接添加到列表
    connect(ui->tree,&QTreeView::doubleClicked,this,&ListWindow::on_tree_doubleClicked);
    //复选框状态变化时级联传播
    connect(treeModel,&QStandardItemModel::itemChanged,this,&ListWindow::on_tree_itemChanged);

    gdb=new GDBProcess();//创建并启动GDB
    gdb->setTempSymbolFileName("tmp_list");//设定临时符号文件名
    gdb->start();
}

ListWindow::~ListWindow()
{
    gdb->unloadSymbolFile();//删除临时文件
    gdb->stop();//结束GDB进程
    delete gdb;
    delete treeModel;
    delete ui;
}

//计算一个节点的全名（沿parent指针向上回溯）
QString ListWindow::getVarFullName(const VarNode &node)
{
    const VarNode *curNode=&node;
    QString fullName=node.name;
    while(curNode->parent->parent->parent)//到父节点为文件节点为止
    {
        if(curNode->name.contains('['))//若为数组元素，父节点为数组名，直接拼接（无需加'.'）
            fullName=curNode->parent->name+fullName;
        else//非数组类型与父节点拼接时还需加一个'.'
            fullName=curNode->parent->name+'.'+fullName;
        curNode=curNode->parent;//指针向上移动一层
    }
    return fullName;
}

//计算一个节点所在的文件名
QString ListWindow::getVarFileName(const VarNode &node,bool isFull)
{
    const VarNode *curNode=&node;
    while(curNode->parent->parent)//到父节点为根节点为止
        curNode=curNode->parent;
    QString filename=curNode->name;
    if(isFull)
        return filename;//返回全路径
    else
        return filename.split("/").last().split("\\").last();//返回文件名部分
}

//解析一个节点的子节点，并更新子节点的可展开状态
void ListWindow::parseVarChildren(VarNode &node)
{
    static QString rawVarInfo="";//展开根节点时保存"info variables"结果，展开文件名时直接从中解析，提高效率

    if(!gdb->isRunning())//GDB进程未运行，无法解析
    {
        QMessageBox::warning(nullptr,"错误","GDB进程未运行，无法解析变量列表。请检查gdb目录是否正确放置。");
        return;
    }

    if(node.parent==NULL)//传入的是根节点
    {
        rawVarInfo=gdb->runCmd("info variables\r\n");//使用info variables指令列出axf中所有变量
        gdb->removeInnerSection(rawVarInfo,0);//移除内部直接嵌套的部分

        QRegExp fileRx("\\nFile\\s(.*):\\r\\n");//正则匹配获取所有文件名并添加为节点
        fileRx.setMinimal(true);
        int pos=0;
        QStringList fileNameList;//存放已解析的文件名，用于去重
        while((pos=fileRx.indexIn(rawVarInfo,pos))!=-1)
        {
            QString name=fileRx.cap(1);
            if(!fileNameList.contains(name))
            {
                node.append(name);
                node.children.last().expandable=true;
                fileNameList.append(name);
            }
            pos+=fileRx.matchedLength();
        }
    }
    else if(node.parent->parent==NULL)//传入的是文件名节点
    {
        QString regName="";
        for(int i=0;i<node.name.length();i++)//将文件名每个字符转换为16进制格式，用于正则匹配
            regName+=QString("\\x%1").arg((int)node.name.at(i).unicode(),0,16);

        int startPos=0, endPos=0;

        while(true)//循环查找每一个匹配的文件名
        {
            startPos=QRegExp(QString("\\nFile\\s%1:\\r\\n").arg(regName)).indexIn(rawVarInfo,endPos);//找到文件名所在位置
            if(startPos==-1)
                break;
            endPos=QRegExp("\\nFile\\s(.*):\\r\\n").indexIn(rawVarInfo,startPos+1);//找到下一个文件名所在位置
            if(endPos==-1)
                endPos=rawVarInfo.length()-1;

            QStringList varList=gdb->getVarListFromRawOutput(rawVarInfo.mid(startPos,endPos-startPos));//截取两个位置之间的子串解析变量列表
            foreach(QString name,varList)//依次添加子节点并更新可展开状态
            {
                node.append(name);
                node.children.last().expandable=gdb->checkExpandableType(getVarFullName(node.children.last()));
            }
        }
    }
    else//传入的是普通节点
    {
        QString fullName=getVarFullName(node);//计算节点全名
        QString rawVarType=gdb->runCmd(QString("whatis %1\r\n").arg(fullName));//使用whatis指令获取类型
        rawVarType.remove("type = ");
        rawVarType.remove("\r\n(gdb) ");
        if(rawVarType.contains("["))//判定是否为数组类型
        {
            QRegExp rx("\\[(\\d+)\\]");//使用正则表达式提取出第一维长度len
            rx.setMinimal(true);
            rx.indexIn(rawVarType);
            int len=rx.cap(1).toInt();
            for(int i=0;i<len;i++)//添加len个子节点
            {
                node.append(QString("[%1]").arg(i));
                if(i==0)//若是第一个元素，计算是否可展开
                    node.children[0].expandable=gdb->checkExpandableType(getVarFullName(node.children[0]));
                else//若不是第一个元素，直接用前一个元素的可展开状态即可
                    node.children[i].expandable=node.children[i-1].expandable;
            }
        }
        else if(!rawVarType.contains('('))//不是数组类型，排除函数类型，判定是否为可展开类型
        {
            QString detailRawVarType=gdb->runCmd(QString("ptype %1\r\n").arg(fullName));//用ptype指令获取详细类型
            detailRawVarType.remove("type = ");
            detailRawVarType.remove("\r\n(gdb) ");
            if(detailRawVarType.startsWith("struct")||detailRawVarType.startsWith("union")||detailRawVarType.startsWith("class"))//判定为可展开类型
            {
                gdb->removeInnerSection(detailRawVarType,detailRawVarType.indexOf('{')+1);//移除内部直接嵌套的部分
                QStringList varList=gdb->getVarListFromRawOutput(detailRawVarType);//解析出变量列表
                foreach(QString name,varList)//依次添加子节点及其可展开状态
                {
                    node.append(name);
                    node.children.last().expandable=gdb->checkExpandableType(getVarFullName(node.children.last()));
                }
            }
        }
    }
    node.parsed=true;//更新该节点为已解析状态
}

//加载AXF文件
void ListWindow::loadNewAxfFile(const QString &path)
{
    axfPath=path;
    gdb->loadSymbolFile(path);
    updateTree();//更新树状图
}

//更新整个树状图和节点树
void ListWindow::updateTree()
{
    varTree.clear();//从根节点开始递归清理
    varTree.expandable=true;//设定根节点可展开

    QStandardItem *rootItem=new QStandardItem("");//创建根节点对应的item
    rootItem->setData((qlonglong)&varTree);//将item的数据指向根节点
    rootItem->appendRow(new QStandardItem());//附加一个空item让树状图显示为可展开

    treeModel->clear();//清理树状图数据
    treeModel->appendRow(rootItem);//添加根节点item

    ui->tree->expand(rootItem->index());//默认展开根节点，触发解析并显示文件列表
}

//树状图展开槽函数
void ListWindow::on_tree_expanded(const QModelIndex &index)
{
    QStandardItem *item=treeModel->itemFromIndex(index);//获取所展开的item
    VarNode &node=*(VarNode*)(item->data().toULongLong());//获取对应的节点
    if(!node.parsed)//若节点未解析过，则进行解析
    {
        parseVarChildren(node);//解析该节点的子节点，更新各子节点的可展开状态
        item->removeRows(0,item->rowCount());//先清空当前item下的所有子项
        for(int i=0;i<node.children.length();i++)//依次创建并添加各子节点的item
        {
            VarNode &childNode=node.children[i];
            QStandardItem *childItem=new QStandardItem();//创建item
            childItem->setText(childNode.name);//设定item显示变量名
            childItem->setData((qlonglong)&childNode);//建立item到对应节点的寻址方式
            childItem->setCheckable(true);//允许复选
            childItem->setCheckState(item->checkState());//继承父节点的勾选状态
            if(childNode.expandable)//若该子节点可展开，则添加一个空item使其显示为可展开状态
                childItem->appendRow(new QStandardItem());
            item->appendRow(childItem);//子节点item附加到当前被展开的item下
        }
    }
}

//添加到编辑框按钮槽函数
void ListWindow::on_btn_add2edit_clicked()
{
    QModelIndex index=ui->tree->currentIndex();//获取当前所选index
    if(index.row()==-1)
        return;
    VarNode &node=*(VarNode*)(treeModel->itemFromIndex(index)->data().toULongLong());//获取所选节点
    if(node.parent && node.parent->parent)
    {
        QString varName=getVarFullName(node);
        if(ui->cb_use_path->isChecked())
            emit add2Edit("\'"+getVarFileName(node,ui->cb_full_path->isChecked())+"\'::"+varName);
        else
            emit add2Edit(varName);
    }

}

//添加到列表按钮槽函数（逻辑与添加到编辑框相同，仅发送的信号不同）
void ListWindow::on_btn_add2list_clicked()
{
    //优先批量添加已勾选的变量（多个变量时一次全部加入监视列表）
    QStringList checkedVars;
    for(int i=0;i<treeModel->rowCount();i++)
        collectCheckedVars(treeModel->item(i),checkedVars);
    if(!checkedVars.isEmpty())
    {
        foreach(const QString &name,checkedVars)
            emit add2List(name);
        return;
    }

    //未勾选任何变量时，退回原有逻辑：添加当前选中的单个变量
    QModelIndex index=ui->tree->currentIndex();
    if(index.row()==-1)
        return;
    VarNode &node=*(VarNode*)(treeModel->itemFromIndex(index)->data().toULongLong());
    if(node.parent && node.parent->parent)
    {
        QString varName=getVarFullName(node);
        if(ui->cb_use_path->isChecked())
            emit add2List("\'"+getVarFileName(node,ui->cb_full_path->isChecked())+"\'::"+varName);
        else
            emit add2List(varName);
    }
}

//附带文件名选框槽函数
void ListWindow::on_cb_use_path_toggled(bool checked)
{
    ui->cb_full_path->setEnabled(checked);
}

//刷新按钮槽函数
void ListWindow::on_btn_refresh_clicked()
{
    loadNewAxfFile(axfPath);
}

//过滤框内容变化，过滤变量树
void ListWindow::on_txt_filter_textChanged(const QString &text)
{
    for(int r=0;r<treeModel->rowCount();r++)
        applyFilter(treeModel->item(r),text);
}

//递归过滤：节点自身匹配或任一后代可见时保持可见，返回可见性
bool ListWindow::applyFilter(QStandardItem *item,const QString &filter)
{
    if(!item)
        return false;
    bool selfMatch=filter.isEmpty()||item->text().contains(filter,Qt::CaseInsensitive);
    bool childVisible=false;
    for(int r=0;r<item->rowCount();r++)
        if(applyFilter(item->child(r),filter))
            childVisible=true;
    bool visible=selfMatch||childVisible;
    QModelIndex parentIndex=item->parent()?item->parent()->index():QModelIndex();
    ui->tree->setRowHidden(item->row(),parentIndex,!visible);
    return visible;
}

//双击变量直接添加到列表
void ListWindow::on_tree_doubleClicked(const QModelIndex &index)
{
    if(index.row()==-1)
        return;
    QStandardItem *item=treeModel->itemFromIndex(index);
    if(!item || !item->data().isValid())
        return;
    VarNode &node=*(VarNode*)(item->data().toULongLong());
    if(node.parent && node.parent->parent)
    {
        QString varName=getVarFullName(node);
        if(ui->cb_use_path->isChecked())
            emit add2List("\'"+getVarFileName(node,ui->cb_full_path->isChecked())+"\'::"+varName);
        else
            emit add2List(varName);
    }
}

//复选框状态变化槽函数：向下传播到子节点，向上更新父节点
void ListWindow::on_tree_itemChanged(QStandardItem *item)
{
    if(m_blockCheckSignal || !item || !item->isCheckable())
        return;

    Qt::CheckState state=item->checkState();

    m_blockCheckSignal=true;
    propagateCheckDown(item,state);
    m_blockCheckSignal=false;

    QStandardItem *parent=item->parent();
    if(parent && parent->isCheckable())
        updateParentCheckState(parent);
}

//向下递归传播勾选状态
void ListWindow::propagateCheckDown(QStandardItem *item,Qt::CheckState state)
{
    for(int i=0;i<item->rowCount();i++)
    {
        QStandardItem *child=item->child(i);
        if(child && child->isCheckable() && child->checkState()!=state)
        {
            child->setCheckState(state);
            propagateCheckDown(child,state);
        }
    }
}

//根据子节点勾选情况更新父节点状态（全选=Checked/全不选=Unchecked/部分=PartiallyChecked）
void ListWindow::updateParentCheckState(QStandardItem *item)
{
    if(!item || !item->isCheckable())
        return;

    int checked=0,unchecked=0;
    for(int i=0;i<item->rowCount();i++)
    {
        QStandardItem *child=item->child(i);
        if(child && child->isCheckable())
        {
            if(child->checkState()==Qt::Checked)
                checked++;
            else
                unchecked++;
        }
    }

    Qt::CheckState newState;
    if(unchecked==0)
        newState=Qt::Checked;
    else if(checked==0)
        newState=Qt::Unchecked;
    else
        newState=Qt::PartiallyChecked;

    if(item->checkState()!=newState)
    {
        m_blockCheckSignal=true;
        item->setCheckState(newState);
        m_blockCheckSignal=false;
        QStandardItem *grandparent=item->parent();
        if(grandparent && grandparent->isCheckable())
            updateParentCheckState(grandparent);
    }
}

//递归收集已勾选的变量名（跳过文件节点，已勾选的变量不再向下递归）
void ListWindow::collectCheckedVars(QStandardItem *parent,QStringList &list)
{
    for(int i=0;i<parent->rowCount();i++)
    {
        QStandardItem *child=parent->child(i);
        if(!child)
            continue;

        bool isVariable=false;
        if(child->data().isValid())
        {
            VarNode &node=*(VarNode*)(child->data().toULongLong());
            if(node.parent && node.parent->parent)//变量节点（非文件节点、非根节点）
                isVariable=true;
        }

        if(child->isCheckable() && child->checkState()==Qt::Checked && isVariable)
        {
            VarNode &node=*(VarNode*)(child->data().toULongLong());
            QString varName=getVarFullName(node);
            if(ui->cb_use_path->isChecked())
                list<<"\'"+getVarFileName(node,ui->cb_full_path->isChecked())+"\'::"+varName;
            else
                list<<varName;
        }
        else
        {
            collectCheckedVars(child,list);
        }
    }
}

//批量添加已勾选变量到监视列表
void ListWindow::on_btn_add_checked_clicked()
{
    QStringList vars;
    for(int i=0;i<treeModel->rowCount();i++)
        collectCheckedVars(treeModel->item(i),vars);

    if(vars.isEmpty())
    {
        QMessageBox::information(this,"提示","未勾选任何变量，请先在变量树中勾选要添加的变量。");
        return;
    }

    foreach(const QString &name,vars)
        emit add2List(name);
}
