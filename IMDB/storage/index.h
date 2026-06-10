/**
 * @file index.h
 * @brief 索引类头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef INDEX_H
#define INDEX_H

#include <QObject>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QMutex>

/**
 * @brief 索引类（基于QMap的B-Tree索引）
 * 
 * 为指定列创建索引，加速查询操作。
 * 支持：
 * - 插入键值对
 * - 删除键值对
 * - 精确查找
 * - 范围查找
 * - 线程安全
 */
class Index
{
public:
    /**
     * @brief 构造函数
     * @param columnName 索引列名
     */
    explicit Index(const QString& columnName);

    /**
     * @brief 析构函数
     */
    ~Index();

    /**
     * @brief 获取索引列名
     * @return 列名
     */
    QString getColumnName() const;

    /**
     * @brief 插入键值对
     * @param key 索引键
     * @param recordId 记录ID
     * @return 是否插入成功
     */
    bool insert(const QString& key, const QString& recordId);

    /**
     * @brief 删除键值对
     * @param key 索引键
     * @param recordId 记录ID
     * @return 是否删除成功
     */
    bool remove(const QString& key, const QString& recordId);

    /**
     * @brief 精确查找
     * @param key 索引键
     * @return 匹配的记录ID列表
     */
    QStringList find(const QString& key) const;

    /**
     * @brief 范围查找（大于等于startKey，小于等于endKey）
     * @param startKey 起始键
     * @param endKey 结束键
     * @return 匹配的记录ID列表
     */
    QStringList rangeFind(const QString& startKey, const QString& endKey) const;

    /**
     * @brief 前缀查找
     * @param prefix 前缀
     * @return 匹配的记录ID列表
     */
    QStringList prefixFind(const QString& prefix) const;

    /**
     * @brief 获取索引大小（键数量）
     * @return 键数量
     */
    int size() const;

    /**
     * @brief 清空索引
     */
    void clear();

    /**
     * @brief 检查键是否存在
     * @param key 索引键
     * @return 是否存在
     */
    bool contains(const QString& key) const;

    /**
     * @brief 获取所有键
     * @return 键列表
     */
    QStringList keys() const;

private:
    QString                 m_columnName;   ///< 索引列名
    QMap<QString, QStringList>  m_index;   ///< 索引映射表（键 -> 记录ID列表）
    mutable QMutex          m_mutex;        ///< 互斥锁（线程安全）

    // 禁用拷贝
    Index(const Index&);
    Index& operator=(const Index&);
};

#endif // INDEX_H
