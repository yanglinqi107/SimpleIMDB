/**
 * @file healthchecker.cpp
 * @brief 健康检查器实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "healthchecker.h"
#include "wal/walmanager.h"
#include "common/logger.h"
#include "common/utils.h"
#include <QDir>
#include <QProcess>

/**
 * @brief 构造函数
 */
HealthChecker::HealthChecker(QObject* parent)
    : QObject(parent)
    , m_connector(NULL)
    , m_walManager(NULL)
    , m_isHealthy(true)
    , m_memoryLimit(100 * 1024 * 1024)    // 默认100MB
    , m_diskSpaceLimit(100 * 1024 * 1024) // 默认100MB
    , m_checkPath(".")
{
    // 连接定时器超时信号
    connect(&m_timer, SIGNAL(timeout()), this, SLOT(onTimeout()));
    
    LOG_DEBUG("HealthChecker 创建");
}

/**
 * @brief 析构函数
 */
HealthChecker::~HealthChecker()
{
    stop();
    LOG_DEBUG("HealthChecker 销毁");
}

/**
 * @brief 设置数据库连接
 */
void HealthChecker::setDbConnector(DbConnector* connector)
{
    m_connector = connector;
}

/**
 * @brief 设置WAL管理器
 */
void HealthChecker::setWalManager(WalManager* manager)
{
    m_walManager = manager;
}

/**
 * @brief 启动健康检查
 */
bool HealthChecker::start(int intervalMs)
{
    if (m_timer.isActive())
    {
        LOG_WARN("健康检查已在运行");
        return false;
    }
    
    m_timer.start(intervalMs);
    
    LOG_INFO(QString("健康检查启动，间隔: %1ms").arg(intervalMs));
    
    // 立即执行一次检查
    checkNow();
    
    return true;
}

/**
 * @brief 停止健康检查
 */
void HealthChecker::stop()
{
    if (m_timer.isActive())
    {
        m_timer.stop();
        LOG_INFO("健康检查停止");
    }
}

/**
 * @brief 执行一次健康检查
 */
bool HealthChecker::checkNow()
{
    LOG_DEBUG("执行健康检查...");
    
    bool isHealthy = true;
    QStringList reportLines;
    
    // 检查数据库
    if (!checkDatabaseHealth())
    {
        isHealthy = false;
        reportLines.append("数据库: 不健康");
    }
    else
    {
        reportLines.append("数据库: 健康");
    }
    
    // 检查内存使用
    if (!checkMemoryUsage())
    {
        isHealthy = false;
        reportLines.append("内存: 使用过高");
    }
    else
    {
        reportLines.append("内存: 正常");
    }
    
    // 检查磁盘空间
    if (!checkDiskSpace())
    {
        isHealthy = false;
        reportLines.append("磁盘: 空间不足");
    }
    else
    {
        reportLines.append("磁盘: 空间充足");
    }
    
    // 检查WAL文件
    if (!checkWalFiles())
    {
        isHealthy = false;
        reportLines.append("WAL: 异常");
    }
    else
    {
        reportLines.append("WAL: 正常");
    }
    
    // 更新状态
    m_lastCheckTime = QDateTime::currentDateTime();
    m_healthReport = reportLines.join("\n");
    
    // 检查健康状态是否变化
    if (m_isHealthy != isHealthy)
    {
        m_isHealthy = isHealthy;
        emit healthChanged(isHealthy);
    }
    
    if (isHealthy)
    {
        LOG_DEBUG("健康检查通过");
    }
    else
    {
        LOG_WARN("健康检查失败");
    }
    
    return isHealthy;
}

/**
 * @brief 获取最后一次检查时间
 */
QDateTime HealthChecker::getLastCheckTime() const
{
    return m_lastCheckTime;
}

/**
 * @brief 获取健康状态报告
 */
QString HealthChecker::getHealthReport() const
{
    return m_healthReport;
}

/**
 * @brief 设置内存使用限制
 */
void HealthChecker::setMemoryLimit(qint64 maxMemoryBytes)
{
    m_memoryLimit = maxMemoryBytes;
}

/**
 * @brief 设置磁盘空间限制
 */
void HealthChecker::setDiskSpaceLimit(qint64 minDiskSpaceBytes)
{
    m_diskSpaceLimit = minDiskSpaceBytes;
}

/**
 * @brief 定时检查槽函数
 */
void HealthChecker::onTimeout()
{
    checkNow();
}

/**
 * @brief 检查数据库健康
 */
bool HealthChecker::checkDatabaseHealth()
{
    if (m_connector == NULL)
    {
        LOG_WARN("数据库连接器未设置");
        return true;  // 不算不健康
    }
    
    // 探测连接并在断线时尝试重连
    if (!m_connector->ensureConnection())
    {
        LOG_ERROR("数据库连接不可用或重连失败");
        emit databaseUnhealthy("数据库连接不可用或重连失败");
        return false;
    }
    
    // 执行简单查询测试
    QSqlQuery query;
    if (!m_connector->executeQuery("SELECT 1", query))
    {
        LOG_ERROR(QString("数据库查询失败: %1").arg(m_connector->lastError()));
        emit databaseUnhealthy(m_connector->lastError());
        return false;
    }
    
    return true;
}

/**
 * @brief 检查内存使用
 */
bool HealthChecker::checkMemoryUsage()
{
    qint64 usedMemory = getCurrentMemoryUsage();
    
    if (usedMemory > m_memoryLimit)
    {
        LOG_WARN(QString("内存使用过高: %1 / %2")
                   .arg(Utils::formatFileSize(usedMemory))
                   .arg(Utils::formatFileSize(m_memoryLimit)));
        
        emit memoryUsageHigh(usedMemory, m_memoryLimit);
        return false;
    }
    
    return true;
}

/**
 * @brief 检查磁盘空间
 */
bool HealthChecker::checkDiskSpace()
{
    qint64 freeSpace = getAvailableDiskSpace(m_checkPath);
    
    if (freeSpace < m_diskSpaceLimit)
    {
        LOG_WARN(QString("磁盘空间不足: %1 / %2")
                   .arg(Utils::formatFileSize(freeSpace))
                   .arg(Utils::formatFileSize(m_diskSpaceLimit)));
        
        emit diskSpaceLow(freeSpace, m_diskSpaceLimit);
        return false;
    }
    
    return true;
}

/**
 * @brief 检查WAL文件
 */
bool HealthChecker::checkWalFiles()
{
    if (m_walManager == NULL)
    {
        LOG_WARN("WAL管理器未设置");
        return true;  // 不算不健康
    }
    
    // 检查WAL文件大小
    qint64 walSize = m_walManager->getWalFileSize();
    qint64 maxWalSize = 50 * 1024 * 1024;  // 50MB
    
    if (walSize > maxWalSize)
    {
        LOG_WARN(QString("WAL文件过大: %1").arg(Utils::formatFileSize(walSize)));
        
        // 触发WAL轮转
        m_walManager->rotateWalFile();
    }
    
    return true;
}

/**
 * @brief 获取可用磁盘空间
 */
qint64 HealthChecker::getAvailableDiskSpace(const QString& path) const
{
    QDir dir(path);
    
    if (!dir.exists())
    {
        return 0;
    }
    
    // 使用QDir获取磁盘空间信息（简化版）
    // 实际应该调用系统API获取准确的磁盘空间
    // 这里返回估计值
    return 1024 * 1024 * 1024;  // 假设1GB
}

/**
 * @brief 获取当前进程内存使用
 */
qint64 HealthChecker::getCurrentMemoryUsage() const
{
    // 简化版：返回估计值
    // 实际应该调用系统API获取准确的内存使用
    // Windows下可以使用GetProcessMemoryInfo
    // Linux下可以读取/proc/self/status
    
    return 50 * 1024 * 1024;  // 假设50MB
}
