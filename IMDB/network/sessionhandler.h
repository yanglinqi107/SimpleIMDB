/**
 * @file sessionhandler.h
 * @brief 会话处理器头文件 - 桥接TCP消息到SQL引擎
 * @author SimpleIMDB Team
 * @date 2024
 *
 * 职责：
 * 1. 接收 TcpServer 的 messageReceived 信号
 * 2. 判断消息格式（SQL 或 管道协议）
 * 3. 调用 SqlParser 解析 → SqlExecutor 执行
 * 4. 将结果格式化后通过 TcpSocket 回复客户端
 *
 * 支持的协议格式：
 * - SQL 格式：INSERT INTO t (c1,c2) VALUES (v1,v2)   [兼容保留]
 * - 管道协议：INSERT|table|col1=val1|col2=val2      [推荐]
 * - 管道协议：CREATE|table|col1|col2|...             [推荐]
 * - 管道协议：SET_PK|table|pk_col                    [推荐]
 * - 管道协议：UPDATE_OR_INSERT|table|col1=val1|...
 * - 管道协议：SELECT_RANGE|table|col|from|to
 * - 管道协议：DELETE_RANGE|table|col|from|to
 * - 特殊命令：PING → PONG，QUIT → 关闭连接
 */
#ifndef SESSIONHANDLER_H
#define SESSIONHANDLER_H

#include <QObject>
#include <QString>
#include <QHash>

class TcpServer;
class SqlParser;
class SqlExecutor;
class MemoryTable;
class WalWriter;

class SessionHandler : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 构造函数
     * @param server  TCP服务器指针
     * @param parent  父对象
     */
    explicit SessionHandler(TcpServer* server, QObject* parent = NULL);

    /**
     * @brief 析构函数
     */
    ~SessionHandler();

    /**
     * @brief 设置WAL写入器（传递给内部SqlExecutor）
     * @param writer WalWriter指针
     */
    void setWalWriter(WalWriter* writer);

    void setReadOnly(bool readOnly);

    /**
     * @brief 获取SQL执行器（用于启动恢复等外部操作）
     * @return SqlExecutor指针
     */
    SqlExecutor* getExecutor() const;

private slots:
    /**
     * @brief 处理客户端消息（桥接入口）
     * @param socketId  Socket ID
     * @param message   原始消息文本
     */
    void onMessageReceived(int socketId, const QString& message);

private:
    /**
     * @brief 判断消息是否为 SQL 格式
     * @param msg 消息文本
     * @return true 表示 SQL 格式
     */
    bool isSqlFormat(const QString& msg) const;

    /**
     * @brief 处理 SQL 格式请求
     * @param socketId  Socket ID
     * @param sql       SQL 语句
     */
    void handleSqlRequest(int socketId, const QString& sql);

    /**
     * @brief 处理管道协议请求（新版 ProtocolParser + executeCommand）
     * @param socketId  Socket ID
     * @param data      管道协议数据
     */
    void handleProtoRequest(int socketId, const QString& data);

    /**
     * @brief 将 SqlResult 格式化为文本响应
     * @param result SQL执行结果
     * @return 格式化后的文本（不包含尾部换行）
     */
    QString formatResult(const class SqlResult& result) const;

    /**
     * @brief 发送响应给客户端
     * @param socketId  Socket ID
     * @param response  响应文本
     */
    void sendResponse(int socketId, const QString& response);

    void logBusinessClientIfNeeded(int socketId);

private:
    TcpServer*       m_server;    ///< TCP服务器
    SqlParser*       m_parser;    ///< SQL解析器
    SqlExecutor*     m_executor;  ///< SQL执行器
};

#endif // SESSIONHANDLER_H
