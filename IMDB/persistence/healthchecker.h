/**
 * @file healthchecker.h
 * @brief 健康检查器头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef HEALTHCHECKER_H
#define HEALTHCHECKER_H

#include <QObject>
#include <QTimer>
#include <QDateTime>
#include "persistence/dbconnector.h"

/**
 * @brief 健康检查器类
 * 
 * 定期检查系统健康状况，包括：
 * - 数据库连接健康检查
 * - 内存使用情况检查
 * - 磁盘空间检查
 * - WAL文件大小检查
 * 
 * 支持信号通知和自动恢复
 */
class HealthChecker : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 构造函数
     * @param parent 父对象
     */
    explicit HealthChecker(QObject* parent = NULL);

    /**
     * @brief 析构函数
     */
    ~HealthChecker();

    /**
     * @brief 设置数据库连接
     * @param connector DbConnector指针
     */
    void setDbConnector(DbConnector* connector);

    /**
     * @brief 设置WAL管理器
     * @param manager WalManager指针
     */
    void setWalManager(class WalManager* manager);

    /**
     * @brief 启动健康检查
     * @param intervalMs 检查间隔（毫秒）
     * @return 是否启动成功
     */
    bool start(int intervalMs = 60000);  // 默认1分钟

    /**
     * @brief 停止健康检查
     */
    void stop();

    /**
     * @brief 执行一次健康检查
     * @return 健康状态（true表示健康）
     */
    bool checkNow();

    /**
     * @brief 获取最后一次检查时间
     * @return 时间
     */
    QDateTime getLastCheckTime() const;

    /**
     * @brief 获取健康状态报告
     * @return 报告字符串
     */
    QString getHealthReport() const;

    /**
     * @brief 设置内存使用限制
     * @param maxMemoryBytes 最大内存使用（字节）
     */
    void setMemoryLimit(qint64 maxMemoryBytes);

    /**
     * @brief 设置磁盘空间限制
     * @param minDiskSpaceBytes 最小磁盘空间（字节）
     */
    void setDiskSpaceLimit(qint64 minDiskSpaceBytes);

signals:
    /**
     * @brief 健康状态变化信号
     * @param isHealthy 是否健康
     */
    void healthChanged(bool isHealthy);

    /**
     * @brief 数据库不健康信号
     * @param errorMsg 错误消息
     */
    void databaseUnhealthy(const QString& errorMsg);

    /**
     * @brief 内存使用过高信号
     * @param usedBytes 已使用字节数
     * @param limitBytes 限制字节数
     */
    void memoryUsageHigh(qint64 usedBytes, qint64 limitBytes);

    /**
     * @brief 磁盘空间不足信号
     * @param freeBytes 剩余空间（字节）
     * @param limitBytes 限制字节数
     */
    void diskSpaceLow(qint64 freeBytes, qint64 limitBytes);

private slots:
    /**
     * @brief 定时检查槽函数
     */
    void onTimeout();

private:
    /**
     * @brief 检查数据库健康
     * @return 是否健康
     */
    bool checkDatabaseHealth();

    /**
     * @brief 检查内存使用
     * @return 是否健康
     */
    bool checkMemoryUsage();

    /**
     * @brief 检查磁盘空间
     * @return 是否健康
     */
    bool checkDiskSpace();

    /**
     * @brief 检查WAL文件
     * @return 是否健康
     */
    bool checkWalFiles();

    /**
     * @brief 获取可用磁盘空间
     * @param path 路径
     * @return 可用空间（字节）
     */
    qint64 getAvailableDiskSpace(const QString& path) const;

    /**
     * @brief 获取当前进程内存使用
     * @return 内存使用（字节）
     */
    qint64 getCurrentMemoryUsage() const;

private:
    DbConnector*        m_connector;        ///< 数据库连接指针
    class WalManager*  m_walManager;       ///< WAL管理器指针
    QTimer              m_timer;            ///< 定时器
    QDateTime          m_lastCheckTime;    ///< 最后一次检查时间
    bool                m_isHealthy;        ///< 当前健康状态
    QString             m_healthReport;     ///< 健康报告
    qint64              m_memoryLimit;      ///< 内存限制（字节）
    qint64              m_diskSpaceLimit;   ///< 磁盘空间限制（字节）
    QString             m_checkPath;        ///< 检查路径（用于磁盘空间检查）

    // 禁用拷贝
    HealthChecker(const HealthChecker&);
    HealthChecker& operator=(const HealthChecker&);
};

#endif // HEALTHCHECKER_H
