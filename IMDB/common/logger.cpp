/**
 * @file logger.cpp
 * @brief 日志模块实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "logger.h"
#include <QFileInfo>

// 静态成员初始化
Logger* Logger::m_instance = NULL;
QMutex Logger::m_mutex;

/**
 * @brief 获取单例实例（双重检查锁定模式）
 * @return Logger单例指针
 */
Logger& Logger::getInstance()
{
    if (m_instance == NULL)
    {
        QMutexLocker locker(&m_mutex);
        if (m_instance == NULL)
        {
            m_instance = new Logger();
        }
    }
    return *m_instance;
}

/**
 * @brief 私有构造函数
 * @param parent 父对象
 */
Logger::Logger(QObject* parent)
    : QObject(parent)
    , m_level(LOG_INFO)
    , m_maxFileSize(10 * 1024 * 1024)  // 默认10MB
{
}

/**
 * @brief 析构函数
 */
Logger::~Logger()
{
    if (m_logFile.isOpen())
    {
        m_logFile.close();
    }
}

/**
 * @brief 设置日志级别
 * @param level 日志级别
 */
void Logger::setLevel(LogLevel level)
{
    QMutexLocker locker(&m_mutex);
    m_level = level;
}

/**
 * @brief 获取当前日志级别
 * @return 日志级别
 */
LogLevel Logger::getLevel() const
{
    QMutexLocker locker(&m_mutex);
    return m_level;
}

/**
 * @brief 设置日志文件路径
 * @param filePath 日志文件路径
 */
void Logger::setLogFile(const QString& filePath)
{
    QMutexLocker locker(&m_mutex);
    
    // 关闭现有文件
    if (m_logFile.isOpen())
    {
        m_logFile.close();
    }
    
    m_filePath = filePath;
    m_logFile.setFileName(filePath);
    
    // 以追加模式打开文件
    if (!m_logFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
    {
        // 无法打开日志文件，输出到stderr
        fprintf(stderr, "无法打开日志文件: %s\n", filePath.toLocal8Bit().constData());
        return;
    }
    
    m_stream.setDevice(&m_logFile);
    m_stream.setCodec("GBK");
}

/**
 * @brief 获取当前日志文件路径
 * @return 日志文件路径
 */
QString Logger::getLogFile() const
{
    QMutexLocker locker(&m_mutex);
    return m_filePath;
}

/**
 * @brief 记录日志
 * @param level 日志级别
 * @param message 日志消息
 */
void Logger::log(LogLevel level, const QString& message)
{
    // 检查日志级别
    if (level < m_level)
    {
        return;
    }
    
    QMutexLocker locker(&m_mutex);
    
    // 检查日志文件是否需要轮转
    rotateLogFile();
    
    // 格式化消息
    QString formattedMsg = formatMessage(level, message);
    
    // 写入文件
    if (m_logFile.isOpen())
    {
        m_stream << formattedMsg << endl;
        m_stream.flush();
    }
    
    // 同时输出到控制台
    fprintf(stderr, "%s\n", formattedMsg.toLocal8Bit().constData());
}

/**
 * @brief 字符串转日志级别
 * @param levelStr 日志级别字符串
 * @return 日志级别枚举
 */
LogLevel Logger::stringToLevel(const QString& levelStr)
{
    QString str = levelStr.toUpper();
    
    if (str == "DEBUG")
    {
        return LOG_DEBUG;
    }
    else if (str == "INFO")
    {
        return LOG_INFO;
    }
    else if (str == "WARN" || str == "WARNING")
    {
        return LOG_WARN;
    }
    else if (str == "ERROR")
    {
        return LOG_ERROR;
    }
    else if (str == "FATAL")
    {
        return LOG_FATAL;
    }
    
    // 默认返回INFO
    return LOG_INFO;
}

/**
 * @brief 日志级别转字符串
 * @param level 日志级别枚举
 * @return 日志级别字符串
 */
QString Logger::levelToString(LogLevel level)
{
    switch (level)
    {
    case LOG_DEBUG:
        return "DEBUG";
    case LOG_INFO:
        return "INFO";
    case LOG_WARN:
        return "WARN";
    case LOG_ERROR:
        return "ERROR";
    case LOG_FATAL:
        return "FATAL";
    default:
        return "UNKNOWN";
    }
}

/**
 * @brief 检查并轮转日志文件
 */
void Logger::rotateLogFile()
{
    // 如果日志文件未打开，直接返回
    if (!m_logFile.isOpen())
    {
        return;
    }
    
    // 检查文件大小
    QFileInfo fileInfo(m_filePath);
    if (fileInfo.size() < m_maxFileSize)
    {
        return;
    }
    
    // 关闭当前文件
    m_logFile.close();
    
    // 备份旧文件
    QString backupPath = m_filePath + ".old";
    QFile::remove(backupPath);  // 删除旧的备份
    QFile::rename(m_filePath, backupPath);
    
    // 重新打开文件（创建新文件）
    m_logFile.setFileName(m_filePath);
    if (!m_logFile.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        fprintf(stderr, "日志文件轮转失败: %s\n", m_filePath.toLocal8Bit().constData());
        return;
    }
    
    m_stream.setDevice(&m_logFile);
    m_stream.setCodec("GBK");
    
    log(LOG_INFO, "日志文件已轮转");
}

/**
 * @brief 格式化日志消息
 * @param level 日志级别
 * @param message 原始消息
 * @return 格式化后的消息
 */
QString Logger::formatMessage(LogLevel level, const QString& message) const
{
    QString timestamp = QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss.zzz");
    QString levelStr = levelToString(level);
    
    return QString("[%1] [%2] %3")
           .arg(timestamp)
           .arg(levelStr, 5)
           .arg(message);
}
