/**
 * @file record.h
 * @brief 记录类头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef RECORD_H
#define RECORD_H

#include <QObject>
#include <QVariant>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QDateTime>

/**
 * @brief 记录类
 * 
 * 封装一条数据库记录，使用QVariantMap存储字段名-值对。
 * 支持：
 * - 动态字段（无需预定义表结构）
 * - 字段增删改查
 * - 序列化/反序列化
 */
class Record
{
public:
    /**
     * @brief 默认构造函数
     */
    Record();

    /**
     * @brief 析构函数
     */
    ~Record();

    /**
     * @brief 拷贝构造函数
     * @param other 另一个Record对象
     */
    Record(const Record& other);

    /**
     * @brief 赋值操作符
     * @param other 另一个Record对象
     * @return 当前对象引用
     */
    Record& operator=(const Record& other);

    /**
     * @brief 获取记录ID
     * @return 记录ID
     */
    QString getId() const;

    /**
     * @brief 设置记录ID
     * @param id 记录ID
     */
    void setId(const QString& id);

    /**
     * @brief 获取字段值
     * @param column 列名
     * @return 字段值（如果不存在返回QVariant()）
     */
    QVariant getField(const QString& column) const;

    /**
     * @brief 设置字段值
     * @param column 列名
     * @param value 字段值
     */
    void setField(const QString& column, const QVariant& value);

    /**
     * @brief 删除字段
     * @param column 列名
     * @return 是否删除成功
     */
    bool removeField(const QString& column);

    /**
     * @brief 检查字段是否存在
     * @param column 列名
     * @return 是否存在
     */
    bool hasField(const QString& column) const;

    /**
     * @brief 获取所有列名
     * @return 列名列表
     */
    QStringList getColumns() const;

    /**
     * @brief 获取所有字段值
     * @return 字段映射表
     */
    QVariantMap getFields() const;

    /**
     * @brief 设置所有字段值
     * @param fields 字段映射表
     */
    void setFields(const QVariantMap& fields);

    /**
     * @brief 清空所有字段
     */
    void clear();

    /**
     * @brief 获取字段数量
     * @return 字段数量
     */
    int fieldCount() const;

    /**
     * @brief 序列化为字符串
     * @return 序列化后的字符串
     */
    QString toString() const;

    /**
     * @brief 从字符串反序列化
     * @param str 序列化字符串
     * @return 是否反序列化成功
     */
    bool fromString(const QString& str);

    /**
     * @brief 序列化为字节数组（用于WAL）
     * @return 字节数组
     */
    QByteArray toByteArray() const;

    /**
     * @brief 从字节数组反序列化（用于WAL）
     * @param data 字节数组
     * @return 是否反序列化成功
     */
    bool fromByteArray(const QByteArray& data);

private:
    QString       m_id;      ///< 记录ID（唯一标识）
    QVariantMap   m_fields;  ///< 字段映射表
    QDateTime    m_createTime; ///< 创建时间
    QDateTime    m_updateTime; ///< 更新时间
};

#endif // RECORD_H
