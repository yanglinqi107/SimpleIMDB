/**
 * @file sessionhandler.cpp
 * @brief 会话处理器实现 - 桥接TCP消息到SQL引擎
 * @author SimpleIMDB Team
 * @date 2024
 */

#include "sessionhandler.h"
#include "network/tcpserver.h"
#include "network/tcpsocket.h"
#include "network/protocol.h"
#include "network/protocolparser.h"
#include "sql/sqlparser.h"
#include "sql/executor.h"
#include "sql/query.h"
#include "common/logger.h"
#include "wal/walwriter.h"

/**
 * @brief 构造函数
 */
SessionHandler::SessionHandler(TcpServer* server, QObject* parent)
    : QObject(parent)
    , m_server(server)
    , m_parser(new SqlParser(this))
    , m_executor(new SqlExecutor(this))
{
    // 连接 TcpServer 的消息信号到本处理器的槽
    connect(m_server, SIGNAL(messageReceived(int, const QString&)),
            this,     SLOT(onMessageReceived(int, const QString&)));

    LOG_INFO("SessionHandler 初始化完成，SQL引擎已就绪");
}

/**
 * @brief 析构函数
 */
SessionHandler::~SessionHandler()
{
    LOG_DEBUG("SessionHandler 销毁");
}

/**
 * @brief 设置WAL写入器
 */
void SessionHandler::setWalWriter(WalWriter* writer)
{
    if (m_executor != NULL)
    {
        m_executor->setWalWriter(writer);
    }
}

void SessionHandler::setReadOnly(bool readOnly)
{
    if (m_executor != NULL)
    {
        m_executor->setReadOnly(readOnly);
    }
}

/**
 * @brief 获取SQL执行器
 */
SqlExecutor* SessionHandler::getExecutor() const
{
    return m_executor;
}

/**
 * @brief 判断消息是否为 SQL 格式
 *
 * SQL 格式特征：以标准 SQL 关键字开头
 * 管道格式特征：以 CMD|tableName 开头
 */
bool SessionHandler::isSqlFormat(const QString& msg) const
{
    QString upper = msg.trimmed().toUpper();

    // 标准 SQL 关键字开头
    if (upper.startsWith("INSERT ") ||
        upper.startsWith("SELECT ") ||
        upper.startsWith("UPDATE ") ||
        upper.startsWith("DELETE ") ||
        upper.startsWith("CREATE ") ||
        upper.startsWith("DROP ")   ||
        upper.startsWith("SHOW "))
    {
        return true;
    }

    return false;
}

/**
 * @brief 处理客户端消息（桥接入口）
 */
void SessionHandler::onMessageReceived(int socketId, const QString& message)
{
    QString trimmed = message.trimmed();

    if (trimmed.isEmpty())
    {
        return;
    }

    LOG_DEBUG(QString("SessionHandler 收到消息: socketId=%1, msg=%2")
              .arg(socketId).arg(trimmed));

    // 特殊命令
    QString upper = trimmed.toUpper();
    if (upper == "PING")
    {
        TcpSocket* sock = m_server->getConnection(socketId);
        if (sock != NULL)
        {
            sock->setHealthProbe(true);
        }
        sendResponse(socketId, "PONG");
        return;
    }
    if (upper == "QUIT")
    {
        logBusinessClientIfNeeded(socketId);
        sendResponse(socketId, "OK|bye");
        TcpSocket* sock = m_server->getConnection(socketId);
        if (sock != NULL)
        {
            sock->close();
        }
        return;
    }

    logBusinessClientIfNeeded(socketId);

    // 判断协议格式：优先管道协议检测，再走 SQL
    if (ProtocolParser::isProtocol(trimmed))
    {
        handleProtoRequest(socketId, trimmed);
    }
    else if (isSqlFormat(trimmed))
    {
        handleSqlRequest(socketId, trimmed);
    }
    else
    {
        sendResponse(socketId, Protocol::buildErrorResponse(102, "Invalid request format"));
    }
}

/**
 * @brief 处理管道协议请求（新版）
 *
 * 使用 ProtocolParser 解析，Executor::executeCommand 执行。
 */
void SessionHandler::handleProtoRequest(int socketId, const QString& data)
{
    ProtoRequest req = ProtocolParser::parse(data);
    if (req.hasError)
    {
        sendResponse(socketId, QString("-ERR|400|%1").arg(req.errorMsg));
        return;
    }

    QString response;
    m_executor->executeCommand(
        req.command,
        req.tableName,
        req.fields,
        req.createColumns,
        req.createTypes,
        req.pkColumn,
        req.indexColumn,
        req.rangeColumn,
        req.rangeFrom,
        req.rangeTo,
        req.inValues,
        req.setFields,
        response);

    sendResponse(socketId, response);
}

/**
 * @brief 处理 SQL 格式请求
 */
void SessionHandler::handleSqlRequest(int socketId, const QString& sql)
{
    SqlQuery  query;
    SqlResult result;
    QString   errorMsg;

    // 1. 解析 SQL
    if (!m_parser->parse(sql, query, errorMsg))
    {
        sendResponse(socketId, Protocol::buildErrorResponse(101, errorMsg));
        return;
    }

    // 2. 执行 SQL
    if (!m_executor->execute(query, result))
    {
        sendResponse(socketId, Protocol::buildErrorResponse(result.errorCode, result.errorMessage));
        return;
    }

    // 3. 格式化并发送结果
    QString response = formatResult(result);
    sendResponse(socketId, response);
}

/**
 * @brief 将 SqlResult 格式化为文本响应
 *
 * 格式规则：
 * - 成功 + 非查询: OK|message
 * - 成功 + 查询:   OK|row_count|col1=val1,col2=val2;col1=val1,col2=val2;...
 * - 失败:         ERROR|code|message
 */
QString SessionHandler::formatResult(const SqlResult& result) const
{
    if (!result.success)
    {
        return Protocol::buildErrorResponse(result.errorCode, result.errorMessage);
    }

    // SELECT 查询结果：需要格式化行数据
    if (!result.rows.isEmpty())
    {
        QStringList rowStrs;
        for (int i = 0; i < result.rows.size(); ++i)
        {
            const QVariantMap& row = result.rows.at(i);
            QStringList fields;
            QVariantMap::const_iterator it = row.constBegin();
            while (it != row.constEnd())
            {
                fields.append(QString("%1=%2").arg(it.key()).arg(it.value().toString()));
                ++it;
            }
            rowStrs.append(fields.join(","));
        }
        // 格式: OK|行数|行1;行2;行3
        return QString("OK|%1|%2")
               .arg(result.rows.size())
               .arg(rowStrs.join(";"));
    }

    // 非查询操作
    return Protocol::buildOkResponse(result.message);
}

/**
 * @brief 首次收到业务消息时记录客户端连接（PING 探测不打 INFO）
 */
void SessionHandler::logBusinessClientIfNeeded(int socketId)
{
    TcpSocket* sock = m_server->getConnection(socketId);
    if (sock == NULL || sock->isHealthProbe() || sock->isBusinessLogged())
    {
        return;
    }

    sock->setBusinessLogged(true);
    LOG_INFO(QString("客户端已连接: socketId=%1, peer=%2:%3")
             .arg(socketId)
             .arg(sock->getPeerAddress())
             .arg(sock->getPeerPort()));
}

/**
 * @brief 发送响应给客户端
 */
void SessionHandler::sendResponse(int socketId, const QString& response)
{
    TcpSocket* sock = m_server->getConnection(socketId);
    if (sock != NULL)
    {
        sock->sendMessage(response);
    }
    else
    {
        LOG_WARN(QString("SessionHandler: socketId=%1 连接已关闭，无法发送响应").arg(socketId));
    }
}
