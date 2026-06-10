/**
 * @file record.cpp
 * @brief 记录类实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "record.h"
#include "common/utils.h"
#include <QDataStream>
#include <QTextStream>

/**
 * @brief 默认构造函数
 */
Record::Record()
    : m_createTime(QDateTime::currentDateTime())
    , m_updateTime(m_createTime)
{
    // 自动生成唯一ID
    m_id = Utils::generateUniqueId();
}

/**
 * @brief 析构函数
 */
Record::~Record()
{
}

/**
 * @brief 拷贝构造函数
 */
Record::Record(const Record& other)
{
    m_id = other.m_id;
    m_fields = other.m_fields;
    m_createTime = other.m_createTime;
    m_updateTime = other.m_updateTime;
}

/**
 * @brief 赋值操作符
 */
Record& Record::operator=(const Record& other)
{
    if (this != &other)
    {
        m_id = other.m_id;
        m_fields = other.m_fields;
        m_createTime = other.m_createTime;
        m_updateTime = QDateTime::currentDateTime();
    }
    return *this;
}

/**
 * @brief 获取记录ID
 */
QString Record::getId() const
{
    return m_id;
}

/**
 * @brief 设置记录ID
 */
void Record::setId(const QString& id)
{
    m_id = id;
}

/**
 * @brief 获取字段值
 */
QVariant Record::getField(const QString& column) const
{
    if (m_fields.contains(column))
    {
        return m_fields.value(column);
    }
    return QVariant();
}

/**
 * @brief 设置字段值
 */
void Record::setField(const QString& column, const QVariant& value)
{
    m_fields.insert(column, value);
    m_updateTime = QDateTime::currentDateTime();
}

/**
 * @brief 删除字段
 */
bool Record::removeField(const QString& column)
{
    if (m_fields.contains(column))
    {
        m_fields.remove(column);
        m_updateTime = QDateTime::currentDateTime();
        return true;
    }
    return false;
}

/**
 * @brief 检查字段是否存在
 */
bool Record::hasField(const QString& column) const
{
    return m_fields.contains(column);
}

/**
 * @brief 获取所有列名
 */
QStringList Record::getColumns() const
{
    return m_fields.keys();
}

/**
 * @brief 获取所有字段值
 */
QVariantMap Record::getFields() const
{
    return m_fields;
}

/**
 * @brief 设置所有字段值
 */
void Record::setFields(const QVariantMap& fields)
{
    m_fields = fields;
    m_updateTime = QDateTime::currentDateTime();
}

/**
 * @brief 清空所有字段
 */
void Record::clear()
{
    m_fields.clear();
    m_updateTime = QDateTime::currentDateTime();
}

/**
 * @brief 获取字段数量
 */
int Record::fieldCount() const
{
    return m_fields.size();
}

/**
 * @brief 序列化为字符串
 */
QString Record::toString() const
{
    QStringList parts;
    
    // 添加ID
    parts.append(m_id);
    
    // 添加字段
    QVariantMap::const_iterator it = m_fields.begin();
    while (it != m_fields.end())
    {
        QString fieldStr = QString("%1=%2").arg(it.key()).arg(it.value().toString());
        parts.append(fieldStr);
        ++it;
    }
    
    return Utils::joinString(parts, ";");
}

/**
 * @brief 从字符串反序列化
 */
bool Record::fromString(const QString& str)
{
    QStringList parts = Utils::splitString(str, ';');
    
    if (parts.isEmpty())
    {
        return false;
    }
    
    // 第一个部分是ID
    m_id = parts.at(0);
    
    // 后续部分是字段
    for (int i = 1; i < parts.size(); ++i)
    {
        QString part = parts.at(i);
        int eqIndex = part.indexOf('=');
        if (eqIndex != -1)
        {
            QString column = part.left(eqIndex);
            QString value = part.mid(eqIndex + 1);
            m_fields.insert(column, QVariant(value));
        }
    }
    
    m_updateTime = QDateTime::currentDateTime();
    return true;
}

/**
 * @brief 序列化为字节数组（用于WAL）
 */
QByteArray Record::toByteArray() const
{
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream.setVersion(QDataStream::Qt_4_7);
    
    // 写入ID
    stream << m_id;
    
    // 写入字段数量
    stream << static_cast<quint32>(m_fields.size());
    
    // 写入字段
    QVariantMap::const_iterator it = m_fields.begin();
    while (it != m_fields.end())
    {
        stream << it.key();
        stream << it.value();
        ++it;
    }
    
    // 写入时间戳
    stream << m_createTime;
    stream << m_updateTime;
    
    return data;
}

/**
 * @brief 从字节数组反序列化（用于WAL）
 */
bool Record::fromByteArray(const QByteArray& data)
{
    QDataStream stream(data);
    stream.setVersion(QDataStream::Qt_4_7);
    
    // 读取ID
    stream >> m_id;
    
    // 读取字段数量
    quint32 fieldCount = 0;
    stream >> fieldCount;
    
    // 读取字段
    m_fields.clear();
    for (quint32 i = 0; i < fieldCount; ++i)
    {
        QString column;
        QVariant value;
        stream >> column;
        stream >> value;
        m_fields.insert(column, value);
    }
    
    // 读取时间戳
    stream >> m_createTime;
    stream >> m_updateTime;
    
    return (stream.status() == QDataStream::Ok);
}
