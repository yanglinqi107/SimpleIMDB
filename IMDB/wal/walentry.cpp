/**
 * @file walentry.cpp
 * @brief WAL日志条目实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "walentry.h"
#include "common/utils.h"
#include <QDataStream>

/**
 * @brief 默认构造函数
 */
WalEntry::WalEntry()
    : timestamp(QDateTime::currentDateTime())
    , operation(WAL_UNKNOWN)
    , checksum(0)
{
}

/**
 * @brief 析构函数
 */
WalEntry::~WalEntry()
{
}

/**
 * @brief 拷贝构造函数
 */
WalEntry::WalEntry(const WalEntry& other)
{
    timestamp = other.timestamp;
    operation = other.operation;
    tableName = other.tableName;
    data = other.data;
    checksum = other.checksum;
}

/**
 * @brief 赋值操作符
 */
WalEntry& WalEntry::operator=(const WalEntry& other)
{
    if (this != &other)
    {
        timestamp = other.timestamp;
        operation = other.operation;
        tableName = other.tableName;
        data = other.data;
        checksum = other.checksum;
    }
    return *this;
}

/**
 * @brief 计算校验和
 */
quint32 WalEntry::calculateChecksum() const
{
    // 计算时间戳 + 操作 + 表名 + 数据的CRC32
    QByteArray buffer;
    QDataStream stream(&buffer, QIODevice::WriteOnly);
    stream.setVersion(QDataStream::Qt_4_7);
    
    stream << timestamp;
    stream << static_cast<qint32>(operation);
    stream << tableName;
    stream << data;
    
    return Utils::calculateCRC32(buffer.constData(), buffer.size());
}

/**
 * @brief 验证校验和
 */
bool WalEntry::validateChecksum() const
{
    quint32 calculated = calculateChecksum();
    return (calculated == checksum);
}

/**
 * @brief 序列化为字节数组
 */
QByteArray WalEntry::toByteArray() const
{
    QByteArray buffer;
    QDataStream stream(&buffer, QIODevice::WriteOnly);
    stream.setVersion(QDataStream::Qt_4_7);
    
    // 写入时间戳 (8 bytes)
    stream << timestamp;
    
    // 写入操作类型 (4 bytes)
    stream << static_cast<qint32>(operation);
    
    // 写入表名
    stream << tableName;
    
    // 写入数据
    stream << data;
    
    // 写入校验和 (4 bytes)
    stream << checksum;
    
    return buffer;
}

/**
 * @brief 从字节数组反序列化
 */
bool WalEntry::fromByteArray(const QByteArray& data)
{
    QDataStream stream(data);
    stream.setVersion(QDataStream::Qt_4_7);
    
    // 读取时间戳
    stream >> timestamp;
    
    // 读取操作类型
    qint32 op = 0;
    stream >> op;
    operation = static_cast<WalOperation>(op);
    
    // 读取表名
    stream >> tableName;
    
    // 读取数据
    stream >> this->data;
    
    // 读取校验和
    stream >> checksum;
    
    return (stream.status() == QDataStream::Ok);
}

/**
 * @brief 转换为可读字符串
 */
QString WalEntry::toString() const
{
    QString opStr;
    switch (operation)
    {
    case WAL_INSERT:
        opStr = "INSERT";
        break;
    case WAL_UPDATE:
        opStr = "UPDATE";
        break;
    case WAL_DELETE:
        opStr = "DELETE";
        break;
    case WAL_CREATE:
        opStr = "CREATE";
        break;
    case WAL_DROP:
        opStr = "DROP";
        break;
    default:
        opStr = "UNKNOWN";
        break;
    }
    
    return QString("[%1] %2 %3 (checksum=%4)")
           .arg(timestamp.toString("yyyy-MM-dd hh:mm:ss"))
           .arg(opStr)
           .arg(tableName)
           .arg(checksum, 8, 16, QChar('0'));
}
