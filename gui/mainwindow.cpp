/**
 * @file mainwindow.cpp
 * @brief SimpleIMDB GUI 客户端 — 完整增删改查 + 建表
 */

#include "mainwindow.h"
#include "imdbclient.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QSplitter>
#include <QHeaderView>
#include <QInputDialog>
#include <QMessageBox>
#include <QStringList>
#include <QVariantMap>
#include <QSet>
#include <QList>
#include <QtAlgorithms>

// ============================================================
//  CreateTableDialog 实现
// ============================================================

CreateTableDialog::CreateTableDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle("创建新表");
    setMinimumSize(480, 360);

    QVBoxLayout* mainLayout = new QVBoxLayout(this);

    // --- 表名 ---
    QHBoxLayout* nameRow = new QHBoxLayout();
    nameRow->addWidget(new QLabel("表名:"));
    m_tableNameEdit = new QLineEdit();
    nameRow->addWidget(m_tableNameEdit);
    mainLayout->addLayout(nameRow);

    // --- 字段表格 ---
    QLabel* fieldLabel = new QLabel("字段定义 (类型: STRING/INT/FLOAT/TIMESTAMP):");
    mainLayout->addWidget(fieldLabel);

    m_fieldTable = new QTableWidget(1, 3);
    m_fieldTable->setHorizontalHeaderLabels(QStringList() << "列名" << "类型" << "长度");
    m_fieldTable->horizontalHeader()->setStretchLastSection(true);
    m_fieldTable->setSelectionBehavior(QAbstractItemView::SelectRows);

    // 首行默认值（id 由内核自动生成，用户无需定义）
    QTableWidgetItem* colItem = new QTableWidgetItem("");
    colItem->setToolTip("输入字段名，如 name、age 等（不需要 id，内核自动生成）");
    m_fieldTable->setItem(0, 0, colItem);

    // 类型下拉
    QComboBox* typeCombo = new QComboBox();
    typeCombo->addItems(QStringList() << "STRING" << "INT" << "FLOAT" << "TIMESTAMP");
    typeCombo->setCurrentIndex(0);
    m_fieldTable->setCellWidget(0, 1, typeCombo);

    // 长度
    QSpinBox* lenSpin = new QSpinBox();
    lenSpin->setRange(1, 4000);
    lenSpin->setValue(256);
    m_fieldTable->setCellWidget(0, 2, lenSpin);

    mainLayout->addWidget(m_fieldTable);

    // --- 按钮 ---
    QHBoxLayout* fieldBtns = new QHBoxLayout();
    m_addBtn = new QPushButton("添加字段");
    connect(m_addBtn, SIGNAL(clicked()), this, SLOT(onAddField()));
    fieldBtns->addWidget(m_addBtn);

    m_removeBtn = new QPushButton("删除选中字段");
    connect(m_removeBtn, SIGNAL(clicked()), this, SLOT(onRemoveField()));
    fieldBtns->addWidget(m_removeBtn);
    fieldBtns->addStretch();
    mainLayout->addLayout(fieldBtns);

    // --- 确认/取消 ---
    QHBoxLayout* confirmRow = new QHBoxLayout();
    confirmRow->addStretch();
    m_okBtn = new QPushButton("创建表");
    connect(m_okBtn, SIGNAL(clicked()), this, SLOT(accept()));
    confirmRow->addWidget(m_okBtn);
    m_cancelBtn = new QPushButton("取消");
    connect(m_cancelBtn, SIGNAL(clicked()), this, SLOT(reject()));
    confirmRow->addWidget(m_cancelBtn);
    mainLayout->addLayout(confirmRow);
}

QString CreateTableDialog::getTableName() const
{
    return m_tableNameEdit->text().trimmed();
}

/**
 * @brief 获取列定义列表，格式: "col:TYPE:len"
 */
QStringList CreateTableDialog::getColumns() const
{
    QStringList cols;
    for (int r = 0; r < m_fieldTable->rowCount(); ++r)
    {
        QTableWidgetItem* nameItem = m_fieldTable->item(r, 0);
        if (nameItem == NULL || nameItem->text().trimmed().isEmpty())
        {
            continue;
        }

        QString colName = nameItem->text().trimmed();

        // 过滤 id 列（大小写不敏感），id 由内核自动生成
        if (colName.compare("id", Qt::CaseInsensitive) == 0)
        {
            continue;
        }

        // 获取类型
        QString type = "STRING";
        QWidget* typeWidget = m_fieldTable->cellWidget(r, 1);
        if (typeWidget != NULL)
        {
            QComboBox* combo = qobject_cast<QComboBox*>(typeWidget);
            if (combo != NULL)
            {
                type = combo->currentText();
            }
        }

        // 获取长度
        int len = 0;
        QWidget* lenWidget = m_fieldTable->cellWidget(r, 2);
        if (lenWidget != NULL)
        {
            QSpinBox* spin = qobject_cast<QSpinBox*>(lenWidget);
            if (spin != NULL)
            {
                len = spin->value();
            }
        }

        if (type == "STRING" && len > 0)
        {
            cols.append(QString("%1:%2:%3").arg(colName).arg(type).arg(len));
        }
        else if (type != "STRING")
        {
            cols.append(QString("%1:%2").arg(colName).arg(type));
        }
        else
        {
            cols.append(colName);
        }
    }
    return cols;
}

void CreateTableDialog::onAddField()
{
    int r = m_fieldTable->rowCount();
    m_fieldTable->setRowCount(r + 1);

    QTableWidgetItem* colItem = new QTableWidgetItem("");
    m_fieldTable->setItem(r, 0, colItem);

    QComboBox* typeCombo = new QComboBox();
    typeCombo->addItems(QStringList() << "STRING" << "INT" << "FLOAT" << "TIMESTAMP");
    m_fieldTable->setCellWidget(r, 1, typeCombo);

    QSpinBox* lenSpin = new QSpinBox();
    lenSpin->setRange(1, 4000);
    lenSpin->setValue(256);
    m_fieldTable->setCellWidget(r, 2, lenSpin);
}

void CreateTableDialog::onRemoveField()
{
    int r = m_fieldTable->currentRow();
    if (r >= 0 && m_fieldTable->rowCount() > 1)
    {
        m_fieldTable->removeRow(r);
    }
}

// ============================================================
//  MainWindow 实现
// ============================================================

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
    , m_hostEdit(NULL)
    , m_portEdit(NULL)
    , m_connectBtn(NULL)
    , m_statusLabel(NULL)
    , m_tableList(NULL)
    , m_refreshTablesBtn(NULL)
    , m_createTableBtn(NULL)
    , m_dropTableBtn(NULL)
    , m_dataTable(NULL)
    , m_refreshBtn(NULL)
    , m_loadFromDbBtn(NULL)
    , m_insertBtn(NULL)
    , m_updateBtn(NULL)
    , m_deleteBtn(NULL)
    , m_cmdEdit(NULL)
    , m_cmdBtn(NULL)
    , m_logView(NULL)
    , m_client(new ImdbClient(this))
    , m_loading(false)
{
    setupUI();
    setWindowTitle("SimpleIMDB GUI Client - Qt4.7");
    resize(960, 640);
}

MainWindow::~MainWindow()
{
}

void MainWindow::setupUI()
{
    QWidget* central = new QWidget(this);
    QVBoxLayout* mainLayout = new QVBoxLayout(central);
    mainLayout->setSpacing(6);
    mainLayout->setMargin(8);

    // ===== 1. 连接面板 =====
    QGroupBox* connGroup = new QGroupBox("连接");
    QHBoxLayout* connLayout = new QHBoxLayout(connGroup);

    connLayout->addWidget(new QLabel("主机:"));
    m_hostEdit = new QLineEdit("127.0.0.1");
    m_hostEdit->setMaximumWidth(120);
    connLayout->addWidget(m_hostEdit);

    connLayout->addWidget(new QLabel("端口:"));
    m_portEdit = new QLineEdit("3306");
    m_portEdit->setMaximumWidth(60);
    connLayout->addWidget(m_portEdit);

    m_connectBtn = new QPushButton("连接");
    m_connectBtn->setFixedWidth(70);
    connect(m_connectBtn, SIGNAL(clicked()), this, SLOT(onConnect()));
    connLayout->addWidget(m_connectBtn);

    m_statusLabel = new QLabel("未连接");
    m_statusLabel->setStyleSheet("color: red; font-weight: bold;");
    connLayout->addWidget(m_statusLabel);

    connLayout->addStretch();
    mainLayout->addWidget(connGroup);

    // ===== 2. 主体：表列表 + 数据表格 =====
    QSplitter* splitter = new QSplitter(Qt::Horizontal);

    // -- 左侧：表列表 --
    QWidget* leftPanel = new QWidget();
    QVBoxLayout* leftLayout = new QVBoxLayout(leftPanel);
    leftLayout->setMargin(0);

    QLabel* tblTitle = new QLabel("数据库表");
    tblTitle->setStyleSheet("font-weight: bold; font-size: 13px;");
    leftLayout->addWidget(tblTitle);

    QHBoxLayout* tblBtns = new QHBoxLayout();

    m_refreshTablesBtn = new QPushButton("刷新");
    m_refreshTablesBtn->setToolTip("刷新表列表");
    connect(m_refreshTablesBtn, SIGNAL(clicked()), this, SLOT(onRefreshTables()));
    tblBtns->addWidget(m_refreshTablesBtn);

    m_createTableBtn = new QPushButton("建表");
    m_createTableBtn->setToolTip("创建新表");
    connect(m_createTableBtn, SIGNAL(clicked()), this, SLOT(onCreateTable()));
    tblBtns->addWidget(m_createTableBtn);

    m_dropTableBtn = new QPushButton("删表");
    m_dropTableBtn->setToolTip("删除选中表");
    connect(m_dropTableBtn, SIGNAL(clicked()), this, SLOT(onDropTable()));
    tblBtns->addWidget(m_dropTableBtn);

    leftLayout->addLayout(tblBtns);

    m_tableList = new QListWidget();
    connect(m_tableList, SIGNAL(currentTextChanged(const QString&)),
            this, SLOT(onTableSelected(const QString&)));
    leftLayout->addWidget(m_tableList);
    splitter->addWidget(leftPanel);

    // -- 右侧：数据表格 + 工具栏 --
    QWidget* rightPanel = new QWidget();
    QVBoxLayout* rightLayout = new QVBoxLayout(rightPanel);
    rightLayout->setMargin(0);

    QLabel* dataTitle = new QLabel("表数据");
    dataTitle->setStyleSheet("font-weight: bold; font-size: 13px;");
    rightLayout->addWidget(dataTitle);

    QHBoxLayout* toolbar = new QHBoxLayout();

    m_refreshBtn = new QPushButton("刷新数据");
    m_refreshBtn->setToolTip("从内存库重新加载当前表");
    connect(m_refreshBtn, SIGNAL(clicked()), this, SLOT(onRefreshData()));
    toolbar->addWidget(m_refreshBtn);

    m_loadFromDbBtn = new QPushButton("商用库反刷");
    m_loadFromDbBtn->setToolTip("WAL 已全部同步至商用库时，用商用库当前数据覆盖内存表");
    connect(m_loadFromDbBtn, SIGNAL(clicked()), this, SLOT(onLoadFromDb()));
    toolbar->addWidget(m_loadFromDbBtn);
    toolbar->addSpacing(16);

    m_insertBtn = new QPushButton("插入行");
    m_insertBtn->setToolTip("插入一行新数据（逐列输入）");
    connect(m_insertBtn, SIGNAL(clicked()), this, SLOT(onInsert()));
    toolbar->addWidget(m_insertBtn);

    m_updateBtn = new QPushButton("提交修改");
    m_updateBtn->setToolTip("将当前表格的修改提交到数据库");
    connect(m_updateBtn, SIGNAL(clicked()), this, SLOT(onUpdate()));
    toolbar->addWidget(m_updateBtn);

    m_deleteBtn = new QPushButton("删除选中行");
    m_deleteBtn->setToolTip("删除选中的行（支持多选）");
    connect(m_deleteBtn, SIGNAL(clicked()), this, SLOT(onDelete()));
    toolbar->addWidget(m_deleteBtn);

    toolbar->addStretch();
    rightLayout->addLayout(toolbar);

    m_dataTable = new QTableWidget(0, 2);
    m_dataTable->setEditTriggers(QAbstractItemView::DoubleClicked);
    m_dataTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_dataTable->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_dataTable->setAlternatingRowColors(true);
    m_dataTable->horizontalHeader()->setStretchLastSection(true);
    connect(m_dataTable, SIGNAL(cellChanged(int,int)),
            this,       SLOT(onCellChanged(int,int)));
    rightLayout->addWidget(m_dataTable);
    splitter->addWidget(rightPanel);

    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 3);
    mainLayout->addWidget(splitter, 1);

    // ===== 3. 命令面板 =====
    QGroupBox* cmdGroup = new QGroupBox("手动命令（管道协议）");
    QHBoxLayout* cmdLayout = new QHBoxLayout(cmdGroup);

    m_cmdEdit = new QLineEdit();
    m_cmdEdit->setPlaceholderText("输入命令: SELECT_ALL|table / CREATE|t|a:INT|b / ...");
    cmdLayout->addWidget(m_cmdEdit);

    m_cmdBtn = new QPushButton("执行");
    connect(m_cmdBtn, SIGNAL(clicked()), this, SLOT(onExecuteCommand()));
    cmdLayout->addWidget(m_cmdBtn);
    mainLayout->addWidget(cmdGroup);

    // ===== 4. 日志面板 =====
    QGroupBox* logGroup = new QGroupBox("日志");
    QVBoxLayout* logLayout = new QVBoxLayout(logGroup);
    logLayout->setMargin(4);

    m_logView = new QTextEdit();
    m_logView->setReadOnly(true);
    m_logView->setMaximumHeight(120);
    logLayout->addWidget(m_logView);
    mainLayout->addWidget(logGroup);

    // 调试：打印每条发送的协议命令
    connect(m_client, SIGNAL(commandSent(const QString&)),
            this,     SLOT(onDebugCommand(const QString&)));

    setCentralWidget(central);
}

void MainWindow::log(const QString& msg)
{
    m_logView->append(msg);
}

// ============================================================
//  连接/断开
// ============================================================

void MainWindow::onConnect()
{
    QString host = m_hostEdit->text().trimmed();
    int port = m_portEdit->text().toInt();

    log(QString("正在连接 %1:%2...").arg(host).arg(port));

    if (m_client->connectToHost(host, port))
    {
        m_statusLabel->setText(QString("已连接 %1:%2").arg(host).arg(port));
        m_statusLabel->setStyleSheet("color: green; font-weight: bold;");
        m_connectBtn->setText("断开");
        disconnect(m_connectBtn, SIGNAL(clicked()), 0, 0);
        connect(m_connectBtn, SIGNAL(clicked()), this, SLOT(onDisconnect()));
        log("连接成功!");
        onRefreshTables();
    }
    else
    {
        m_statusLabel->setText("连接失败");
        m_statusLabel->setStyleSheet("color: red; font-weight: bold;");
        log("连接失败!");
    }
}

void MainWindow::onDisconnect()
{
    m_client->disconnect();
    m_statusLabel->setText("未连接");
    m_statusLabel->setStyleSheet("color: red; font-weight: bold;");
    m_connectBtn->setText("连接");
    disconnect(m_connectBtn, SIGNAL(clicked()), 0, 0);
    connect(m_connectBtn, SIGNAL(clicked()), this, SLOT(onConnect()));
    log("已断开");
}

// ============================================================
//  表操作
// ============================================================

void MainWindow::onRefreshTables()
{
    if (!m_client->isConnected()) return;

    m_tableList->clear();
    m_currentTable.clear();
    m_dataTable->clear();
    m_dataTable->setRowCount(0);
    m_dataTable->setColumnCount(0);

    QStringList tables = m_client->listTables();
    for (int i = 0; i < tables.size(); ++i)
    {
        m_tableList->addItem(tables.at(i));
    }
    log(QString("刷新: %1 张表").arg(tables.size()));
}

void MainWindow::onTableSelected(const QString& table)
{
    m_currentTable = table;
    loadTableData(table);
}

void MainWindow::onCreateTable()
{
    if (!m_client->isConnected())
    {
        QMessageBox::warning(this, "提示", "请先连接数据库");
        return;
    }

    CreateTableDialog dlg(this);
    if (dlg.exec() != QDialog::Accepted)
    {
        return;
    }

    QString tableName = dlg.getTableName();
    if (tableName.isEmpty())
    {
        QMessageBox::warning(this, "错误", "表名不能为空");
        return;
    }

    QStringList cols = dlg.getColumns();
    if (cols.isEmpty())
    {
        QMessageBox::warning(this, "错误", "至少需要一个字段");
        return;
    }

    // 拼接: CREATE|table|col1:TYPE:len|...   (跳过 列名=id, id由内核自动生成)
    QString cmd = QString("CREATE|%1").arg(tableName);
    for (int i = 0; i < cols.size(); ++i)
    {
        QString col = cols.at(i);
        // 提取列名（去掉 :TYPE:len 后缀）
        int colonPos = col.indexOf(':');
        QString colName = (colonPos != -1) ? col.left(colonPos) : col;
        if (colName.toUpper() == "ID")
        {
            continue;  // id 由内核自动生成，跳过
        }
        cmd += "|" + col;
    }

    log(QString("建表命令: %1").arg(cmd));
    ImdbResponse resp = m_client->sendCommand(cmd);

    if (resp.ok)
    {
        log(QString("建表成功: %1").arg(resp.message));
        onRefreshTables();
    }
    else
    {
        log(QString("建表失败: %1").arg(resp.message));
        QMessageBox::warning(this, "错误", resp.message);
    }
}

void MainWindow::onDropTable()
{
    if (!m_client->isConnected())
    {
        QMessageBox::warning(this, "提示", "请先连接数据库");
        return;
    }
    if (m_currentTable.isEmpty())
    {
        QMessageBox::warning(this, "提示", "请先选中要删除的表");
        return;
    }

    int ret = QMessageBox::question(this, "确认删除",
                                     QString("确定删除表 [%1] 吗？\n此操作不可逆。").arg(m_currentTable),
                                     QMessageBox::Yes | QMessageBox::No,
                                     QMessageBox::No);
    if (ret != QMessageBox::Yes)
    {
        return;
    }

    ImdbResponse resp = m_client->sendCommand(QString("DROP|%1").arg(m_currentTable));
    if (resp.ok)
    {
        log(QString("删除表成功: %1").arg(m_currentTable));
        onRefreshTables();
    }
    else
    {
        log(QString("删除表失败: %1").arg(resp.message));
        QMessageBox::warning(this, "错误", resp.message);
    }
}

// ============================================================
//  数据加载
// ============================================================

namespace {

const int RowIdRole = Qt::UserRole + 1;

bool isIdColumn(const QString& col)
{
    return col.compare("id", Qt::CaseInsensitive) == 0;
}

} // namespace

QString MainWindow::getRowInternalId(int row) const
{
    for (int c = 0; c < m_dataTable->columnCount(); ++c)
    {
        QTableWidgetItem* item = m_dataTable->item(row, c);
        if (item != NULL && item->data(RowIdRole).isValid())
        {
            return item->data(RowIdRole).toString();
        }
    }
    return QString();
}

void MainWindow::setRowInternalId(int row, const QString& id)
{
    if (id.isEmpty() || m_dataTable->columnCount() == 0)
    {
        return;
    }

    QTableWidgetItem* item = m_dataTable->item(row, 0);
    if (item == NULL)
    {
        item = new QTableWidgetItem("");
        item->setFlags(item->flags() | Qt::ItemIsEditable);
        m_dataTable->setItem(row, 0, item);
    }
    item->setData(RowIdRole, id);
}

void MainWindow::loadTableData(const QString& tableName)
{
    if (!m_client->isConnected() || tableName.isEmpty())
    {
        return;
    }

    m_loading = true;        // 屏蔽 cellChanged，防止加载时误标脏
    m_dirtyRows.clear();      // 重新加载数据，清除脏标记

    ImdbResponse resp = m_client->selectAll(tableName);
    if (!resp.ok)
    {
        log(QString("查询失败: %1").arg(resp.message));
        m_loading = false;
        return;
    }

    // 空表：通过 DESC 获取列名（无论当前 columnCount 是多少，都要按表名刷新）
    if (resp.rows.isEmpty())
    {
        ImdbResponse descResp = m_client->sendCommand(
                    QString("DESC|%1").arg(tableName));
        if (descResp.ok && descResp.rows.size() > 0)
        {
            QStringList cols;
            for (int i = 0; i < descResp.rows.size(); ++i)
            {
                QString col = descResp.rows.at(i).value("col").toString();
                if (!isIdColumn(col))
                {
                    cols.append(col);
                }
            }
            // 先清除所有列，再设置新列信息（不展示 id 列）
            m_dataTable->setColumnCount(0);
            m_dataTable->setColumnCount(cols.size());
            m_dataTable->setHorizontalHeaderLabels(cols);
        }
        else
        {
            // DESC 失败时用默认值（至少保留 id 列）
            m_dataTable->setColumnCount(0);
        }
        m_dataTable->setRowCount(0);
        log(QString("[%1] 空表 (0 行, %2 列)")
                    .arg(tableName).arg(m_dataTable->columnCount()));
        m_loading = false;
        return;
    }

    // 收集所有列名
    QSet<QString> colSet;
    for (int i = 0; i < resp.rows.size(); ++i)
    {
        const QVariantMap& row = resp.rows.at(i);
        QMapIterator<QString, QVariant> it(row);
        while (it.hasNext())
        {
            it.next();
            colSet.insert(it.key());
        }
    }

    // 界面不展示 id 列，仅保留用户字段（按字母序）
    QString idColName;
    QSet<QString> displayColSet;
    QSetIterator<QString> colIt(colSet);
    while (colIt.hasNext())
    {
        QString col = colIt.next();
        if (isIdColumn(col))
        {
            idColName = col;
        }
        else
        {
            displayColSet.insert(col);
        }
    }
    QList<QString> restCols = displayColSet.toList();
    qSort(restCols);
    QStringList columns;
    for (int i = 0; i < restCols.size(); ++i)
    {
        columns.append(restCols.at(i));
    }

    // 设置表头
    m_dataTable->setColumnCount(0);  // 先清除所有列（包括表头标签）
    m_dataTable->setRowCount(0);
    m_dataTable->setColumnCount(columns.size());
    m_dataTable->setHorizontalHeaderLabels(columns);

    // 填入数据
    m_loading = true;   // 屏蔽 cellChanged 信号
    m_dataTable->setRowCount(resp.rows.size());
    for (int r = 0; r < resp.rows.size(); ++r)
    {
        const QVariantMap& row = resp.rows.at(r);
        for (int c = 0; c < columns.size(); ++c)
        {
            QString val = row.value(columns.at(c)).toString();
            QTableWidgetItem* item = new QTableWidgetItem(val);
            item->setFlags(item->flags() | Qt::ItemIsEditable);
            m_dataTable->setItem(r, c, item);
        }
        if (!idColName.isEmpty())
        {
            setRowInternalId(r, row.value(idColName).toString());
        }
    }
    m_loading = false;  // 恢复 cellChanged 信号

    m_dataTable->resizeColumnsToContents();

    log(QString("[%1] %2 行, %3 列")
        .arg(tableName).arg(resp.rows.size()).arg(columns.size()));
    m_loading = false;   // 恢复 cellChanged 响应
}

void MainWindow::onRefreshData()
{
    if (!m_currentTable.isEmpty())
    {
        loadTableData(m_currentTable);
    }
}

void MainWindow::onLoadFromDb()
{
    if (!m_client->isConnected())
    {
        QMessageBox::warning(this, "提示", "请先连接服务器");
        return;
    }
    if (m_currentTable.isEmpty())
    {
        QMessageBox::warning(this, "提示", "请先在左侧选中一张表");
        return;
    }

    int ret = QMessageBox::question(this, "商用库反刷",
                                    QString("将用商用库中表「%1」的当前数据覆盖内存库，\n"
                                            "且要求 WAL 已全部同步至商用库。\n\n是否继续？")
                                    .arg(m_currentTable),
                                    QMessageBox::Yes | QMessageBox::No,
                                    QMessageBox::No);
    if (ret != QMessageBox::Yes)
    {
        return;
    }

    log(QString(">> LOAD_FROM_DB|%1").arg(m_currentTable));
    ImdbResponse resp = m_client->loadFromDb(m_currentTable);
    if (resp.ok)
    {
        log(QString("<< %1").arg(resp.message));
        QMessageBox::information(this, "成功", resp.message);
        loadTableData(m_currentTable);
    }
    else
    {
        log(QString("<< %1").arg(resp.message));
        QMessageBox::warning(this, "反刷失败", resp.message);
    }
}

// ============================================================
//  数据增删改
// ============================================================

void MainWindow::onInsert()
{
    if (m_currentTable.isEmpty())
    {
        QMessageBox::warning(this, "提示", "请先选中一个表");
        return;
    }
    if (m_dataTable->columnCount() == 0)
    {
        QMessageBox::warning(this, "提示", "表无列定义，请先刷新数据");
        return;
    }

    int newRow = m_dataTable->rowCount();
    m_dataTable->setRowCount(newRow + 1);
    for (int c = 0; c < m_dataTable->columnCount(); ++c)
    {
        QTableWidgetItem* item = new QTableWidgetItem("");
        item->setFlags(item->flags() | Qt::ItemIsEditable);
        m_dataTable->setItem(newRow, c, item);
    }
    m_dataTable->selectRow(newRow);
    m_dirtyRows.insert(newRow);  // 新行标记为脏
    log("已添加空行 — 编辑后点击「提交修改」");
}

void MainWindow::onCellChanged(int row, int col)
{
    Q_UNUSED(col);
    if (m_loading) return;   // 加载数据期间不标脏
    m_dirtyRows.insert(row);
}

void MainWindow::markRowDirty(int row)
{
    m_dirtyRows.insert(row);
}

void MainWindow::onUpdate()
{
    if (m_currentTable.isEmpty())
    {
        QMessageBox::warning(this, "提示", "请先选中一个表");
        return;
    }
    if (m_dirtyRows.isEmpty())
    {
        QMessageBox::information(this, "提示", "没有需要提交的修改");
        return;
    }

    int successCount = 0;
    QList<int> succeededRows;

    QSetIterator<int> it(m_dirtyRows);
    while (it.hasNext())
    {
        int r = it.next();
        if (r >= m_dataTable->rowCount()) continue;

        QString idVal = getRowInternalId(r);

        // 根据是否有内部 id 决定使用 INSERT 还是 UPDATE_OR_INSERT
        QString cmd;
        if (!idVal.isEmpty())
        {
            cmd = QString("UPDATE_OR_INSERT|%1").arg(m_currentTable);
        }
        else
        {
            cmd = QString("INSERT|%1").arg(m_currentTable);
        }

        QStringList fieldParts;
        if (!idVal.isEmpty())
        {
            fieldParts.append(QString("id=%1").arg(idVal));
        }

        for (int c = 0; c < m_dataTable->columnCount(); ++c)
        {
            QString col = m_dataTable->horizontalHeaderItem(c)
                             ? m_dataTable->horizontalHeaderItem(c)->text()
                             : QString("col%1").arg(c);

            QTableWidgetItem* item = m_dataTable->item(r, c);
            QString val = item ? item->text() : "";

            fieldParts.append(QString("%1=%2").arg(col).arg(val));
        }

        for (int i = 0; i < fieldParts.size(); ++i)
        {
            cmd += QString("|%1").arg(fieldParts.at(i));
        }

        ImdbResponse resp = m_client->sendCommand(cmd);
        if (resp.ok)
        {
            ++successCount;
            succeededRows.append(r);
        }
        else
        {
            log(QString("<< 提交失败: %1").arg(resp.message));
        }
    }

    // 只清除成功提交的行，失败的行保留脏标记允许用户重试
    for (int i = 0; i < succeededRows.size(); ++i)
    {
        m_dirtyRows.remove(succeededRows.at(i));
    }

    int totalDirty = m_dirtyRows.size() + successCount;
    log(QString("提交完成: %1/%2 行（%3 行待重试）")
        .arg(successCount).arg(totalDirty).arg(m_dirtyRows.size()));
    // 有提交成功的行才刷新，失败的行保留让用户修改后重试
    if (successCount > 0)
    {
        onRefreshData();
    }
}

void MainWindow::onDelete()
{
    if (m_currentTable.isEmpty())
    {
        QMessageBox::warning(this, "提示", "请先选中一个表");
        return;
    }

    QList<QTableWidgetItem*> selected = m_dataTable->selectedItems();
    if (selected.isEmpty())
    {
        QMessageBox::warning(this, "提示", "请先选中要删除的行");
        return;
    }

    QSet<int> rowsToDelete;
    for (int i = 0; i < selected.size(); ++i)
    {
        rowsToDelete.insert(selected.at(i)->row());
    }

    int ret = QMessageBox::question(this, "确认删除",
                                     QString("确定删除 %1 行吗？").arg(rowsToDelete.size()),
                                     QMessageBox::Yes | QMessageBox::No,
                                     QMessageBox::No);
    if (ret != QMessageBox::Yes) return;

    int deletedCount = 0;
    QSetIterator<int> rit(rowsToDelete);
    while (rit.hasNext())
    {
        int r = rit.next();
        QString id = getRowInternalId(r);

        if (!id.isEmpty())
        {
            // 已存在的行 → DELETE
            ImdbResponse resp = m_client->sendCommand(
                QString("DELETE|%1|id=%2").arg(m_currentTable).arg(id));
            if (resp.ok) ++deletedCount;
        }
        else
        {
            // 新行无 id → 直接从表格移除即可
            ++deletedCount;
        }
    }

    log(QString("删除完成: %1/%2 行").arg(deletedCount).arg(rowsToDelete.size()));
    onRefreshData();
}

// ============================================================
//  手动命令
// ============================================================

void MainWindow::onExecuteCommand()
{
    QString cmd = m_cmdEdit->text().trimmed();
    if (cmd.isEmpty()) return;

    if (cmd.toUpper() == "CLEAR")
    {
        m_logView->clear();
        m_cmdEdit->clear();
        return;
    }

    ImdbResponse resp = m_client->sendCommand(cmd);

    if (resp.ok)
    {
        log(QString("[命令] %1 → %2").arg(cmd).arg(resp.message));
    }
    else
    {
        log(QString("[命令] %1 → 失败: %2").arg(cmd).arg(resp.message));
    }

    m_cmdEdit->clear();

    // 建表/删表后刷新表列表
    QString upperCmd = cmd.toUpper();
    if (upperCmd.startsWith("CREATE") || upperCmd.startsWith("DROP"))
    {
        onRefreshTables();
    }
}

void MainWindow::onDebugCommand(const QString& cmd)
{
    log(QString("[发送] %1").arg(cmd));
}
