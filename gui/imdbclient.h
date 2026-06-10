/**
 * @file imdbclient.h
 * @brief SimpleIMDB TCP 客户端 — 封装管道协议通信
 */

#ifndef IMDBCLIENT_H
#define IMDBCLIENT_H

#include <QObject>
#include <QTcpSocket>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QAbstractSocket>

/**
 * @brief 管道协议响应结构
 */
struct ImdbResponse
{
    bool        ok;          ///< 是否成功
    QString     message;     ///< 消息文本
    int         rowCount;    ///< 行数
    QList<QVariantMap> rows; ///< 数据行列表

    ImdbResponse() : ok(false), rowCount(0) {}
};

class ImdbClient : public QObject
{
    Q_OBJECT

public:
    explicit ImdbClient(QObject* parent = NULL);
    ~ImdbClient();

    /** @brief 连接到 SimpleIMDB 服务器 */
    bool connectToHost(const QString& host, int port);

    /** @brief 断开连接 */
    void disconnect();

    /** @brief 是否已连接 */
    bool isConnected() const;

    /** @brief 发送管道命令并等待响应 */
    ImdbResponse sendCommand(const QString& cmd);

    /** @brief 列出所有表 */
    QStringList listTables();

    /** @brief 查询全表数据 */
    ImdbResponse selectAll(const QString& tableName);

    /** @brief 从商用库反刷指定表到内存库（LOAD_FROM_DB） */
    ImdbResponse loadFromDb(const QString& tableName);

signals:
    void connected();
    void disconnected();
    void errorOccurred(const QString& error);
    void commandSent(const QString& cmd);   ///< 调试：每条发送的命令

private slots:
    void onSocketError(QAbstractSocket::SocketError err);

private:
    /** @brief 发送一行并读取直到响应结束 */
    QString sendAndRead(const QString& line);

    /** @brief 解析管道响应 */
    ImdbResponse parseResponse(const QString& raw);

    QTcpSocket* m_socket;
};

#endif // IMDBCLIENT_H
