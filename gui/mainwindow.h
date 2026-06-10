/**
 * @file mainwindow.h
 * @brief SimpleIMDB GUI 客户端主窗口
 */

#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QTableWidget>
#include <QListWidget>
#include <QTextEdit>
#include <QComboBox>
#include <QDialog>
#include <QSpinBox>

class ImdbClient;

/**
 * @brief 建表对话框 — 自定义字段名称、类型、长度
 */
class CreateTableDialog : public QDialog
{
    Q_OBJECT
public:
    explicit CreateTableDialog(QWidget* parent = NULL);
    QString getTableName() const;
    QStringList getColumns() const;  // "col:TYPE:len" 格式（不含id，id由内核自动生成）

private slots:
    void onAddField();
    void onRemoveField();

private:
    QLineEdit*      m_tableNameEdit;
    QTableWidget*   m_fieldTable;  // 列: field_name, type, length
    QPushButton*    m_addBtn;
    QPushButton*    m_removeBtn;
    QPushButton*    m_okBtn;
    QPushButton*    m_cancelBtn;
};

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = NULL);
    ~MainWindow();

private slots:
    void onConnect();
    void onDisconnect();
    void onRefreshTables();
    void onTableSelected(const QString& table);
    void onRefreshData();
    void onLoadFromDb();
    void onCreateTable();
    void onDropTable();
    void onInsert();
    void onUpdate();
    void onDelete();
    void onExecuteCommand();
    void onDebugCommand(const QString& cmd);
    void onCellChanged(int row, int col);

private:
    void setupUI();
    void log(const QString& msg);
    void loadTableData(const QString& tableName);
    void markRowDirty(int row);
    QString getRowInternalId(int row) const;
    void setRowInternalId(int row, const QString& id);

    // === 内部状态 ===
    bool          m_loading;         ///< 正在加载数据，屏蔽 cellChanged 信号

    // === 连接面板 ===
    QLineEdit*    m_hostEdit;
    QLineEdit*    m_portEdit;
    QPushButton*  m_connectBtn;
    QLabel*       m_statusLabel;

    // === 表列表面板 ===
    QListWidget*  m_tableList;
    QPushButton*  m_refreshTablesBtn;
    QPushButton*  m_createTableBtn;
    QPushButton*  m_dropTableBtn;

    // === 数据面板 ===
    QTableWidget* m_dataTable;
    QPushButton*  m_refreshBtn;
    QPushButton*  m_loadFromDbBtn;
    QPushButton*  m_insertBtn;
    QPushButton*  m_updateBtn;
    QPushButton*  m_deleteBtn;

    // === 命令面板 ===
    QLineEdit*    m_cmdEdit;
    QPushButton*  m_cmdBtn;

    // === 日志面板 ===
    QTextEdit*    m_logView;

    // === 内核 ===
    ImdbClient*   m_client;
    QString       m_currentTable;
    QSet<int>     m_dirtyRows;        ///< 待提交的脏行索引
};

#endif // MAINWINDOW_H
