/**
 * @file writeoperation.h
 * @brief 写操作结构体头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef WRITEOPERATION_H
#define WRITEOPERATION_H

#include <QObject>
#include <QString>
#include <QByteArray>
#include <QDateTime>

/**
 * @brief 写操作类型枚举
 */
enum WriteOperationType
{
    WRITE_UNKNOWN = 0,    ///< 未知操作
    WRITE_INSERT  = 1,    ///< INSERT操作
    WRITE_UPDATE  = 2,    ///< UPDATE操作
    WRITE_DELETE  = 3     ///< DELETE操作
};

/**
 * @brief 写操作结构体
 * 
 * 封装一条写操作（INSERT/UPDATE/DELETE），
 * 用于异步持久化到磁盘。
 */
struct WriteOperation
{
    QDateTime          timestamp;      ///< 时间戳
    WriteOperationType type;          ///< 操作类型
    QString             tableName;     ///< 表名
    QByteArray         data;          ///< 数据（序列化后的记录）
    QString             recordId;      ///< 记录ID

    /**
     * @brief 默认构造函数
     */
    WriteOperation();

    /**
     * @brief 析构函数
     */
    ~WriteOperation();

    /**
     * @brief 拷贝构造函数
     */
    WriteOperation(const WriteOperation& other);

    /**
     * @brief 赋值操作符
     */
    WriteOperation& operator=(const WriteOperation& other);

    /**
     * @brief 转换为可读字符串
     * @return 字符串表示
     */
    QString toString() const;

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
};

#endif // WRITEOPERATION_H
