/**
 * @file config.h
 * @brief 配置管理模块头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef CONFIG_H
#define CONFIG_H

#include <QObject>
#include <QSettings>
#include <QMutex>
#include <QVariant>
#include <QString>
#include <QStringList>
#include <QHash>

/**
 * @brief 配置管理类（单例模式）
 * 
 * 负责加载和管理INI格式配置文件，
 * 支持按节（Section）组织配置项。
 * 线程安全，使用QMutex保护。
 */
class Config : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 获取单例实例
     * @return Config单例指针
     */
    static Config& getInstance();

    /**
     * @brief 加载配置文件
     * @param filePath 配置文件路径（INI格式）
     * @return 是否加载成功
     */
    bool loadFromFile(const QString& filePath);

    /**
     * @brief 合并加载配置文件（覆盖已有键，保留未出现的键）
     * @param filePath 配置文件路径
     * @return 是否加载成功
     */
    bool mergeFromFile(const QString& filePath);

    /**
     * @brief 保存到配置文件
     * @param filePath 配置文件路径（如果为空，使用当前文件路径）
     * @return 是否保存成功
     */
    bool saveToFile(const QString& filePath = QString());

    /**
     * @brief 获取配置值
     * @param section 节名称
     * @param key 键名称
     * @param defaultValue 默认值
     * @return 配置值
     */
    QVariant getValue(const QString& section, const QString& key,
                     const QVariant& defaultValue = QVariant()) const;

    /**
     * @brief 设置配置值
     * @param section 节名称
     * @param key 键名称
     * @param value 配置值
     */
    void setValue(const QString& section, const QString& key,
                  const QVariant& value);

    /**
     * @brief 获取指定节的所有键
     * @param section 节名称
     * @return 键列表
     */
    QStringList getKeys(const QString& section) const;

    /**
     * @brief 获取指定节的所有值
     * @param section 节名称
     * @return 键值对哈希表
     */
    QHash<QString, QVariant> getSection(const QString& section) const;

    /**
     * @brief 检查配置项是否存在
     * @param section 节名称
     * @param key 键名称
     * @return 是否存在
     */
    bool contains(const QString& section, const QString& key) const;

    /**
     * @brief 删除配置项
     * @param section 节名称
     * @param key 键名称
     */
    void remove(const QString& section, const QString& key);

    /**
     * @brief 清空所有配置
     */
    void clear();

    /**
     * @brief 获取配置文件路径
     * @return 文件路径
     */
    QString getFilePath() const;

private:
    /**
     * @brief 私有构造函数（单例模式）
     */
    Config(QObject* parent = NULL);

    /**
     * @brief 私有析构函数
     */
    ~Config();

    /**
     * @brief 禁用拷贝构造函数
     */
    Config(const Config&);

    /**
     * @brief 禁用赋值操作符
     */
    Config& operator=(const Config&);

private:
    static Config*   m_instance;  ///< 单例实例指针
    static QMutex    m_mutex;     ///< 互斥锁（用于线程安全）

    QSettings*       m_settings;  ///< QSettings实例
    QString          m_filePath;  ///< 配置文件路径
};

#endif // CONFIG_H
