/**
 * @file walentry.h
 * @brief WAL日志条目头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef WALENTRY_H
#define WALENTRY_H

#include <QString>
#include <QByteArray>
#include <QDateTime>
#include <QtGlobal>

/**
 * @brief WAL操作类型枚举
 */
enum WalOperation
{
    WAL_UNKNOWN       = 0,  ///< 未知操作
    WAL_INSERT        = 1,  ///< INSERT操作
    WAL_UPDATE        = 2,  ///< UPDATE操作
    WAL_DELETE        = 3,  ///< DELETE操作
    WAL_CREATE        = 4,  ///< CREATE TABLE操作
    WAL_DROP          = 5,  ///< DROP TABLE操作
    WAL_SET_PK        = 6,  ///< 设置主键
    WAL_CREATE_INDEX  = 7   ///< 创建索引
};

/**
 * @brief WAL日志条目结构体
 * 
 * 表示一条WAL日志记录，包含：
 * - 时间戳
 * - 操作类型
 * - 表名
 * - 数据（序列化后的记录）
 * - 校验和
 * 
 * WAL文件格式（二进制）：
 * - Timestamp (8 bytes, qint64)
 * - Operation (4 bytes, qint32)
 * - TableName length (4 bytes) + data
 * - Data length (4 bytes) + data
 * - Checksum (4 bytes, quint32)
 */
struct WalEntry
{
    QDateTime   timestamp;   ///< 时间戳
    WalOperation operation;   ///< 操作类型
    QString     tableName;    ///< 表名
    QByteArray  data;        ///< 数据（序列化后的记录）
    quint32     checksum;     ///< 校验和（CRC32）

    /**
     * @brief 默认构造函数
     */
    WalEntry();

    /**
     * @brief 析构函数
     */
    ~WalEntry();

    /**
     * @brief 拷贝构造函数
     */
    WalEntry(const WalEntry& other);

    /**
     * @brief 赋值操作符
     */
    WalEntry& operator=(const WalEntry& other);

    /**
     * @brief 计算校验和
     * @return 校验和
     */
    quint32 calculateChecksum() const;

    /**
     * @brief 验证校验和
     * @return 是否有效
     */
    bool validateChecksum() const;

    /**
     * @brief 序列化为字节数组
     * @return 字节数组
     */
    QByteArray toByteArray() const;

    /**
     * @brief 从字节数组反序列化
     * @param data 字节数组
     * @return 是否反序列化成功
     */
    bool fromByteArray(const QByteArray& data);

    /**
     * @brief 转换为可读字符串
     * @return 字符串表示
     */
    QString toString() const;
};

#endif // WALENTRY_H
