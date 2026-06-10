/**
 * @file index.cpp
 * @brief 索引类实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "index.h"
#include "common/mutex.h"

/**
 * @brief 构造函数
 * @param columnName 索引列名
 */
Index::Index(const QString& columnName)
    : m_columnName(columnName)
{
}

/**
 * @brief 析构函数
 */
Index::~Index()
{
    clear();
}

/**
 * @brief 获取索引列名
 */
QString Index::getColumnName() const
{
    return m_columnName;
}

/**
 * @brief 插入键值对
 */
bool Index::insert(const QString& key, const QString& recordId)
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    if (key.isEmpty() || recordId.isEmpty())
    {
        return false;
    }
    
    // 如果键已存在，追加到列表
    if (m_index.contains(key))
    {
        QStringList& idList = m_index[key];
        if (!idList.contains(recordId))
        {
            idList.append(recordId);
        }
    }
    else
    {
        // 新键，创建列表
        QStringList idList;
        idList.append(recordId);
        m_index.insert(key, idList);
    }
    
    return true;
}

/**
 * @brief 删除键值对
 */
bool Index::remove(const QString& key, const QString& recordId)
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    if (!m_index.contains(key))
    {
        return false;
    }
    
    QStringList& idList = m_index[key];
    idList.removeAll(recordId);
    
    // 如果列表为空，删除键
    if (idList.isEmpty())
    {
        m_index.remove(key);
    }
    
    return true;
}

/**
 * @brief 精确查找
 */
QStringList Index::find(const QString& key) const
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    if (m_index.contains(key))
    {
        return m_index.value(key);
    }
    
    return QStringList();
}

/**
 * @brief 范围查找
 */
QStringList Index::rangeFind(const QString& startKey, const QString& endKey) const
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    QStringList result;
    
    // QMap自动按键排序，使用迭代器遍历
    QMap<QString, QStringList>::const_iterator it = m_index.lowerBound(startKey);
    while (it != m_index.end() && it.key() <= endKey)
    {
        result.append(it.value());
        ++it;
    }
    
    return result;
}

/**
 * @brief 前缀查找
 */
QStringList Index::prefixFind(const QString& prefix) const
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    QStringList result;
    QString startKey = prefix;
    QString endKey = prefix;
    
    // 计算前缀范围（字符串技巧）
    if (!prefix.isEmpty())
    {
        QChar lastChar = prefix.at(prefix.length() - 1);
        endKey = prefix.mid(0, prefix.length() - 1) + QChar(lastChar.unicode() + 1);
    }
    
    return rangeFind(startKey, endKey);
}

/**
 * @brief 获取索引大小
 */
int Index::size() const
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    return m_index.size();
}

/**
 * @brief 清空索引
 */
void Index::clear()
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    m_index.clear();
}

/**
 * @brief 检查键是否存在
 */
bool Index::contains(const QString& key) const
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    return m_index.contains(key);
}

/**
 * @brief 获取所有键
 */
QStringList Index::keys() const
{
    Mutex locker(&m_mutex);
    Q_UNUSED(locker);
    
    return m_index.keys();
}
