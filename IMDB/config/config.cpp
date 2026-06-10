/**
 * @file config.cpp
 * @brief 配置管理模块实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "config.h"
#include "common/logger.h"

// 静态成员初始化
Config* Config::m_instance = NULL;
QMutex Config::m_mutex;

/**
 * @brief 获取单例实例（双重检查锁定模式）
 * @return Config单例指针
 */
Config& Config::getInstance()
{
    if (m_instance == NULL)
    {
        QMutexLocker locker(&m_mutex);
        if (m_instance == NULL)
        {
            m_instance = new Config();
        }
    }
    return *m_instance;
}

/**
 * @brief 私有构造函数
 * @param parent 父对象
 */
Config::Config(QObject* parent)
    : QObject(parent)
    , m_settings(NULL)
{
}

/**
 * @brief 析构函数
 */
Config::~Config()
{
    if (m_settings != NULL)
    {
        delete m_settings;
        m_settings = NULL;
    }
}

/**
 * @brief 加载配置文件
 * @param filePath 配置文件路径
 * @return 是否加载成功
 */
bool Config::loadFromFile(const QString& filePath)
{
    QMutexLocker locker(&m_mutex);
    
    // 如果已有QSettings实例，先删除
    if (m_settings != NULL)
    {
        delete m_settings;
        m_settings = NULL;
    }
    
    // 创建新的QSettings实例（INI格式）
    m_settings = new QSettings(filePath, QSettings::IniFormat);
    m_filePath = filePath;
    
    // 检查是否加载成功
    if (m_settings->status() != QSettings::NoError)
    {
        LOG_ERROR(QString("加载配置文件失败: %1").arg(filePath));
        delete m_settings;
        m_settings = NULL;
        return false;
    }
    
    LOG_INFO(QString("配置文件加载成功: %1").arg(filePath));
    return true;
}

/**
 * @brief 合并加载配置文件
 */
bool Config::mergeFromFile(const QString& filePath)
{
    QMutexLocker locker(&m_mutex);

    if (m_settings == NULL)
    {
        return loadFromFile(filePath);
    }

    QSettings overlay(filePath, QSettings::IniFormat);
    if (overlay.status() != QSettings::NoError)
    {
        LOG_ERROR(QString("合并配置文件失败: %1").arg(filePath));
        return false;
    }

    QStringList groups = overlay.childGroups();
    for (int g = 0; g < groups.size(); ++g)
    {
        const QString& section = groups.at(g);
        overlay.beginGroup(section);
        QStringList keys = overlay.childKeys();
        for (int k = 0; k < keys.size(); ++k)
        {
            const QString& key = keys.at(k);
            m_settings->setValue(QString("%1/%2").arg(section).arg(key),
                                 overlay.value(key));
        }
        overlay.endGroup();
    }

    LOG_INFO(QString("配置文件已合并: %1").arg(filePath));
    return true;
}

/**
 * @brief 保存到配置文件
 * @param filePath 配置文件路径
 * @return 是否保存成功
 */
bool Config::saveToFile(const QString& filePath)
{
    QMutexLocker locker(&m_mutex);
    
    if (m_settings == NULL)
    {
        LOG_ERROR("未加载配置文件");
        return false;
    }
    
    QString path = filePath.isEmpty() ? m_filePath : filePath;
    
    // QSettings自动同步，强制同步到磁盘
    m_settings->sync();
    
    if (m_settings->status() != QSettings::NoError)
    {
        LOG_ERROR(QString("保存配置文件失败: %1").arg(path));
        return false;
    }
    
    LOG_INFO(QString("配置文件保存成功: %1").arg(path));
    return true;
}

/**
 * @brief 获取配置值
 * @param section 节名称
 * @param key 键名称
 * @param defaultValue 默认值
 * @return 配置值
 */
QVariant Config::getValue(const QString& section, const QString& key,
                         const QVariant& defaultValue) const
{
    QMutexLocker locker(&m_mutex);
    
    if (m_settings == NULL)
    {
        return defaultValue;
    }
    
    // 构造节.键格式
    QString keyPath = QString("%1/%2").arg(section).arg(key);
    return m_settings->value(keyPath, defaultValue);
}

/**
 * @brief 设置配置值
 * @param section 节名称
 * @param key 键名称
 * @param value 配置值
 */
void Config::setValue(const QString& section, const QString& key,
                      const QVariant& value)
{
    QMutexLocker locker(&m_mutex);
    
    if (m_settings == NULL)
    {
        LOG_WARN("未加载配置文件，无法设置值");
        return;
    }
    
    // 构造节.键格式
    QString keyPath = QString("%1/%2").arg(section).arg(key);
    m_settings->setValue(keyPath, value);
}

/**
 * @brief 获取指定节的所有键
 * @param section 节名称
 * @return 键列表
 */
QStringList Config::getKeys(const QString& section) const
{
    QMutexLocker locker(&m_mutex);
    
    if (m_settings == NULL)
    {
        return QStringList();
    }
    
    // 进入节组
    m_settings->beginGroup(section);
    QStringList keys = m_settings->childKeys();
    m_settings->endGroup();
    
    return keys;
}

/**
 * @brief 获取指定节的所有值
 * @param section 节名称
 * @return 键值对哈希表
 */
QHash<QString, QVariant> Config::getSection(const QString& section) const
{
    QMutexLocker locker(&m_mutex);
    
    QHash<QString, QVariant> result;
    
    if (m_settings == NULL)
    {
        return result;
    }
    
    // 进入节组
    m_settings->beginGroup(section);
    QStringList keys = m_settings->childKeys();
    
    for (int i = 0; i < keys.size(); ++i)
    {
        QString key = keys.at(i);
        result.insert(key, m_settings->value(key));
    }
    
    m_settings->endGroup();
    
    return result;
}

/**
 * @brief 检查配置项是否存在
 * @param section 节名称
 * @param key 键名称
 * @return 是否存在
 */
bool Config::contains(const QString& section, const QString& key) const
{
    QMutexLocker locker(&m_mutex);
    
    if (m_settings == NULL)
    {
        return false;
    }
    
    QString keyPath = QString("%1/%2").arg(section).arg(key);
    return m_settings->contains(keyPath);
}

/**
 * @brief 删除配置项
 * @param section 节名称
 * @param key 键名称
 */
void Config::remove(const QString& section, const QString& key)
{
    QMutexLocker locker(&m_mutex);
    
    if (m_settings == NULL)
    {
        return;
    }
    
    QString keyPath = QString("%1/%2").arg(section).arg(key);
    m_settings->remove(keyPath);
}

/**
 * @brief 清空所有配置
 */
void Config::clear()
{
    QMutexLocker locker(&m_mutex);
    
    if (m_settings != NULL)
    {
        m_settings->clear();
    }
}

/**
 * @brief 获取配置文件路径
 * @return 文件路径
 */
QString Config::getFilePath() const
{
    QMutexLocker locker(&m_mutex);
    return m_filePath;
}
