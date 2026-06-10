/**
 * @file imdbclient.cpp
 * @brief SimpleIMDB TCP 客户端实现
 */

#include "imdbclient.h"
#include <QHostAddress>
#include <QStringList>

ImdbClient::ImdbClient(QObject* parent)
    : QObject(parent)
    , m_socket(new QTcpSocket(this))
{
    connect(m_socket, SIGNAL(connected()),    this, SIGNAL(connected()));
    connect(m_socket, SIGNAL(disconnected()), this, SIGNAL(disconnected()));
    connect(m_socket, SIGNAL(error(QAbstractSocket::SocketError)),
            this, SLOT(onSocketError(QAbstractSocket::SocketError)));
}

ImdbClient::~ImdbClient()
{
    disconnect();
}

bool ImdbClient::connectToHost(const QString& host, int port)
{
    m_socket->connectToHost(QHostAddress(host), port);
    return m_socket->waitForConnected(3000);
}

void ImdbClient::disconnect()
{
    if (m_socket->state() == QAbstractSocket::ConnectedState)
    {
        m_socket->write("QUIT\n");
        m_socket->waitForBytesWritten(500);
    }
    m_socket->close();
}

bool ImdbClient::isConnected() const
{
    return (m_socket->state() == QAbstractSocket::ConnectedState);
}

/**
 * @brief 发送一行命令并读取完整响应（处理TCP分包）
 */
QString ImdbClient::sendAndRead(const QString& line)
{
    m_socket->write(line.toUtf8() + "\n");
    if (!m_socket->waitForBytesWritten(2000))
    {
        return QString();
    }

    // 循环读取直到响应完整（+END 或 +OK 或 -ERR），防止TCP分包截断
    QString response;
    for (int retry = 0; retry < 10; ++retry)
    {
        if (!m_socket->waitForReadyRead(500))
        {
            break;  // 无新数据，结束
        }
        response += QString::fromUtf8(m_socket->readAll());

        if (response.contains("+END"))
        {
            break;  // 查询响应完整
        }
        if (response.startsWith("+OK"))
        {
            break;  // 操作成功
        }
        if (response.startsWith("-ERR"))
        {
            break;  // 错误响应
        }
    }
    return response.trimmed();
}

/**
 * @brief 解析管道协议响应
 */
ImdbResponse ImdbClient::parseResponse(const QString& raw)
{
    ImdbResponse resp;

    if (raw.isEmpty())
    {
        resp.ok = false;
        resp.message = "无响应";
        return resp;
    }

    if (raw.startsWith("-ERR"))
    {
        resp.ok = false;
        resp.message = raw;
        return resp;
    }

    if (raw.startsWith("+OK"))
    {
        resp.ok = true;
        resp.message = raw;
        return resp;
    }

    // +ROWS|count
    if (raw.startsWith("+ROWS"))
    {
        resp.ok = true;
        QStringList lines = raw.split('\n', QString::SkipEmptyParts);

        // 首行: +ROWS|count
        if (lines.size() >= 1)
        {
            QStringList headerParts = lines.at(0).split('|');
            if (headerParts.size() >= 2)
            {
                resp.rowCount = headerParts.at(1).toInt();
            }
        }

        // 数据行和 +END
        for (int i = 1; i < lines.size(); ++i)
        {
            QString line = lines.at(i);
            if (line == "+END")
            {
                break;
            }
            if (line.startsWith("|"))
            {
                line = line.mid(1);  // 去掉前导 |
                QVariantMap row;
                QStringList fields = line.split('|');
                for (int j = 0; j < fields.size(); ++j)
                {
                    QString field = fields.at(j);
                    int eq = field.indexOf('=');
                    if (eq != -1)
                    {
                        QString key   = field.left(eq);
                        QString value = field.mid(eq + 1);
                        row.insert(key, QVariant(value));
                    }
                }
                resp.rows.append(row);
            }
        }
        resp.message = QString("返回 %1 行").arg(resp.rowCount);
    }

    return resp;
}

/**
 * @brief 发送管道命令
 */
ImdbResponse ImdbClient::sendCommand(const QString& cmd)
{
    emit commandSent(cmd);
    QString raw = sendAndRead(cmd);
    return parseResponse(raw);
}

/**
 * @brief 列出所有表
 */
QStringList ImdbClient::listTables()
{
    QStringList names;
    ImdbResponse resp = sendCommand("SHOW_TABLES");

    if (resp.ok)
    {
        for (int i = 0; i < resp.rows.size(); ++i)
        {
            QString tableName = resp.rows.at(i).value("table").toString();
            if (!tableName.isEmpty())
            {
                names.append(tableName);
            }
        }
    }
    return names;
}

/**
 * @brief 查询全表
 */
ImdbResponse ImdbClient::selectAll(const QString& tableName)
{
    return sendCommand(QString("SELECT_ALL|%1").arg(tableName));
}

ImdbResponse ImdbClient::loadFromDb(const QString& tableName)
{
    return sendCommand(QString("LOAD_FROM_DB|%1").arg(tableName));
}

// socket error handler
void ImdbClient::onSocketError(QAbstractSocket::SocketError err)
{
    Q_UNUSED(err);
    emit errorOccurred(m_socket->errorString());
}
