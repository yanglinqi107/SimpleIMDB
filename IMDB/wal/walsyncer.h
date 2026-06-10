/**
 * @file walsyncer.h
 * @brief WAL同步器头文件 - 从WAL文件同步数据到商用库
 * @author SimpleIMDB Team
 * @date 2024
 *
 * 核心职责：
 * 1. 定期读取WAL文件中未同步的条目
 * 2. 将WAL条目转化为商用库写操作（INSERT/UPDATE/DELETE/CREATE/DROP）
 * 3. 通过DbConnector直接写入商用库
 * 4. 使用checkpoint文件持久化同步进度
 *
 * 宕机一致性保证：
 * - WAL是唯一真实数据源（source of truth）
 * - 商用库是从WAL派生的副本
 * - checkpoint记录已同步的WAL条目数
 * - 重启后从checkpoint继续同步，不丢失不重复
 * - 所有操作设计为幂等（REPLACE INTO + IF EXISTS）
 */
#ifndef WALSYNCER_H
#define WALSYNCER_H

#include <QObject>
#include <QThread>
#include <QMutex>
#include <QString>
#include <QList>
#include <QByteArray>

class WalManager;
class WalReader;
class DbConnector;
struct WalEntry;

/**
 * @brief WAL同步器类
 *
 * 工作模式：
 * - 启动后进入循环，每隔 m_checkIntervalMs 毫秒唤醒一次
 * - 读取WAL文件中所有条目，跳过已同步的（通过checkpoint）
 * - 将新条目批量同步到商用库
 * - 同步成功后更新checkpoint
 * - 如果商用库断联，日志告警后等待下次重试（不丢弃条目）
 */
class WalSyncer : public QThread
{
    Q_OBJECT

public:
    /**
     * @brief 构造函数
     * @param parent 父对象
     */
    explicit WalSyncer(QObject* parent = NULL);

    /**
     * @brief 析构函数
     */
    ~WalSyncer();

    /**
     * @brief 设置WAL管理器（用于读取WAL文件）
     * @param manager WalManager指针
     */
    void setWalManager(WalManager* manager);

    /**
     * @brief 设置数据库连接器（用于写入商用库）
     * @param connector DbConnector指针
     */
    void setDbConnector(DbConnector* connector);

    /**
     * @brief 设置检查间隔（毫秒）
     * @param intervalMs 间隔毫秒数
     */
    void setCheckInterval(int intervalMs);

    /**
     * @brief 获取检查间隔
     * @return 间隔毫秒数
     */
    int getCheckInterval() const;

    /**
     * @brief 设置checkpoint文件路径
     * @param path 文件路径
     */
    void setCheckpointFile(const QString& path);

    /**
     * @brief 获取已同步的条目数
     * @return 已同步条目数
     */
    int getSyncedCount() const;

    /**
     * @brief 获取待同步的条目数
     * @return 待同步条目数
     */
    int getPendingCount() const;

    /**
     * @brief 当前 WAL 是否已全部同步至商用库（无待同步条目）
     */
    bool isFullySynced() const;

    /**
     * @brief 从 checkpoint 文件读取已同步条数
     */
    static bool readCheckpointFile(const QString& path, int& outCount);

    /**
     * @brief 将已同步条数写入 checkpoint 文件
     */
    static bool writeCheckpointFile(const QString& path, int count);

    /**
     * @brief 停止同步线程
     */
    void stop();

signals:
    /**
     * @brief 商用库同步断点推进（供主库复制到从库）
     */
    void checkpointUpdated(int syncedCount);
    /**
     * @brief 同步完成一批条目
     * @param count 同步的条目数
     */
    void syncCompleted(int count);

    /**
     * @brief 同步错误（商用库不可达等）
     * @param errorMsg 错误消息
     */
    void syncError(const QString& errorMsg);

protected:
    /**
     * @brief 线程运行函数
     */
    void run();

private:
    /**
     * @brief 从checkpoint文件加载同步进度
     * @return 是否加载成功
     */
    bool loadCheckpoint();

    /**
     * @brief 保存同步进度到checkpoint文件
     * @return 是否保存成功
     */
    bool saveCheckpoint();

    /**
     * @brief 在商用库中创建表
     * @param tableName 表名
     * @param colData 列名数据（逗号分隔）
     * @return 是否成功
     */
    bool createTableInDb(const QString& tableName, const QByteArray& colData);

    /**
     * @brief 在商用库中删除表
     * @param tableName 表名
     * @return 是否成功
     */
    bool dropTableInDb(const QString& tableName);

    /**
     * @brief 向商用库同步一条记录
     * @param tableName 表名
     * @param recordId 记录ID
     * @param data WAL 中序列化的 Record（落库时拆成各列写入）
     * @return 是否成功
     */
    bool syncRecord(const QString& tableName,
                    const QString& recordId,
                    const QByteArray& data);

private:
    WalManager*   m_walManager;      ///< WAL管理器
    DbConnector*  m_connector;       ///< 商用库连接器
    WalReader*    m_reader;          ///< WAL读取器（内部创建）
    QString       m_checkpointFile;  ///< checkpoint文件路径
    int           m_syncedCount;     ///< 已同步的WAL条目数
    int           m_checkIntervalMs; ///< 检查间隔（毫秒）
    bool          m_stopped;         ///< 停止标志
    mutable QMutex m_mutex;          ///< 互斥锁

    // 禁用拷贝
    WalSyncer(const WalSyncer&);
    WalSyncer& operator=(const WalSyncer&);
};

#endif // WALSYNCER_H
