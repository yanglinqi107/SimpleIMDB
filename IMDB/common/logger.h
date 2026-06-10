/**
 * @file logger.h
 * @brief 日志模块头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef LOGGER_H
#define LOGGER_H

#include <QObject>
#include <QFile>
#include <QTextStream>
#include <QDateTime>
#include <QMutex>
#include <QString>
#include <QHash>

/**
 * @brief 日志级别枚举
 */
enum LogLevel
{
    LOG_DEBUG = 0,   ///< 调试信息
    LOG_INFO  = 1,   ///< 普通信息
    LOG_WARN  = 2,   ///< 警告信息
    LOG_ERROR = 3,   ///< 错误信息
    LOG_FATAL = 4    ///< 致命错误
};

/**
 * @brief 日志模块类（单例模式）
 * 
 * 提供分级日志功能，支持：
 * - 日志级别过滤
 * - 文件输出（带轮转）
 * - 线程安全
 */
class Logger : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 获取单例实例
     * @return Logger单例指针
     */
    static Logger& getInstance();

    /**
     * @brief 设置日志级别
     * @param level 日志级别
     */
    void setLevel(LogLevel level);

    /**
     * @brief 获取当前日志级别
     * @return 日志级别
     */
    LogLevel getLevel() const;

    /**
     * @brief 设置日志文件路径
     * @param filePath 日志文件路径
     */
    void setLogFile(const QString& filePath);

    /**
     * @brief 获取当前日志文件路径
     * @return 日志文件路径
     */
    QString getLogFile() const;

    /**
     * @brief 记录日志
     * @param level 日志级别
     * @param message 日志消息
     */
    void log(LogLevel level, const QString& message);

    /**
     * @brief 字符串转日志级别
     * @param levelStr 日志级别字符串
     * @return 日志级别枚举
     */
    static LogLevel stringToLevel(const QString& levelStr);

    /**
     * @brief 日志级别转字符串
     * @param level 日志级别枚举
     * @return 日志级别字符串
     */
    static QString levelToString(LogLevel level);

private:
    /**
     * @brief 私有构造函数（单例模式）
     */
    Logger(QObject* parent = NULL);

    /**
     * @brief 私有析构函数
     */
    ~Logger();

    /**
     * @brief 禁用拷贝构造函数
     */
    Logger(const Logger&);

    /**
     * @brief 禁用赋值操作符
     */
    Logger& operator=(const Logger&);

    /**
     * @brief 检查并轮转日志文件
     * 
     * 当日志文件超过10MB时，自动备份并创建新文件
     */
    void rotateLogFile();

    /**
     * @brief 格式化日志消息
     * @param level 日志级别
     * @param message 原始消息
     * @return 格式化后的消息
     */
    QString formatMessage(LogLevel level, const QString& message) const;

private:
    static Logger*  m_instance;    ///< 单例实例指针
    static QMutex   m_mutex;       ///< 互斥锁

    LogLevel        m_level;       ///< 当前日志级别
    QFile           m_logFile;     ///< 日志文件
    QTextStream     m_stream;      ///< 文本输出流
    QString         m_filePath;    ///< 日志文件路径
    qint64          m_maxFileSize; ///< 日志文件最大大小（默认10MB）
};

// 便捷宏定义
#define LOG_DEBUG(msg)   Logger::getInstance().log(LOG_DEBUG, msg)
#define LOG_INFO(msg)    Logger::getInstance().log(LOG_INFO, msg)
#define LOG_WARN(msg)    Logger::getInstance().log(LOG_WARN, msg)
#define LOG_ERROR(msg)   Logger::getInstance().log(LOG_ERROR, msg)
#define LOG_FATAL(msg)   Logger::getInstance().log(LOG_FATAL, msg)

#endif // LOGGER_H
