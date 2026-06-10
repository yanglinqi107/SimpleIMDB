/**
 * @file walmanager.h
 * @brief WAL管理器头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef WALMANAGER_H
#define WALMANAGER_H

#include <QObject>
#include <QFile>
#include <QDir>
#include <QMutex>
#include <QString>
#include <QList>
#include <QDataStream>
#include "wal/walentry.h"

/**
 * @brief WAL管理器类
 * 
 * 管理WAL文件的创建、写入、读取、轮转。
 * 支持：
 * - 创建WAL文件
 * - 写入WAL条目
 * - 读取WAL条目
 * - WAL文件轮转
 * - 校验和验证
 */
class WalManager : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 构造函数
     * @param walDir WAL目录
     * @param parent 父对象
     */
    explicit WalManager(const QString& walDir, QObject* parent = NULL);

    /**
     * @brief 析构函数
     */
    ~WalManager();

    /**
     * @brief 初始化WAL管理器
     * @return 是否初始化成功
     */
    bool initialize();

    /**
     * @brief 写入WAL条目
     * @param entry WAL条目
     * @return 是否写入成功
     */
    bool writeEntry(const WalEntry& entry);

    /**
     * @brief 读取所有WAL条目（仅当前文件，保留兼容）
     * @return WAL条目列表
     */
    QList<WalEntry> readAllEntries();

    /**
     * @brief 读取WAL目录下所有历史文件的全部条目
     * 
     * 按文件名排序（时间戳），遍历所有 wal_*.log 文件，
     * 逐文件读取并合并。用于启动恢复和WAL同步。
     * @return WAL条目列表（所有文件的总和）
     */
    QList<WalEntry> readAllWalFiles();

    /**
     * @brief 读取指定表的所有WAL条目
     * @param tableName 表名
     * @return WAL条目列表
     */
    QList<WalEntry> readEntriesByTable(const QString& tableName);

    /**
     * @brief 删除WAL文件
     * @return 是否删除成功
     */
    bool deleteWalFile();

    /**
     * @brief 轮转WAL文件
     * 
     * 关闭当前WAL文件，创建新的WAL文件
     * @return 是否轮转成功
     */
    bool rotateWalFile();

    /**
     * @brief 获取当前WAL文件路径
     * @return 文件路径
     */
    QString getCurrentWalFile() const;

    /**
     * @brief 获取WAL文件大小
     * @return 文件大小（字节）
     */
    qint64 getWalFileSize() const;

    /**
     * @brief 检查WAL文件是否超过指定大小
     * @param maxSize 最大大小（字节）
     * @return 是否超过
     */
    bool isWalFileExceeds(qint64 maxSize) const;

    /**
     * @brief 同步WAL到磁盘
     * @return 是否同步成功
     */
    bool syncToDisk();

    /**
     * @brief 获取WAL目录
     * @return 目录路径
     */
    QString getWalDir() const;

    /**
     * @brief 设置WAL目录
     * @param walDir 目录路径
     */
    void setWalDir(const QString& walDir);

private:
    /**
     * @brief 生成新的WAL文件名
     * @return 文件名
     */
    QString generateWalFileName();

    /**
     * @brief 打开WAL文件
     * @param fileName 文件名
     * @return 是否打开成功
     */
    bool openWalFile(const QString& fileName);

    /**
     * @brief 关闭WAL文件
     */
    void closeWalFile();

    /**
     * @brief 写入WAL条目到文件
     * @param entry WAL条目
     * @param file QFile指针
     * @return 是否写入成功
     */
    bool writeEntryToFile(const WalEntry& entry, QFile* file);

    /**
     * @brief 从文件读取WAL条目
     * @param file QFile指针
     * @param entry [输出] WAL条目
     * @return 是否读取成功
     */
    bool readEntryFromFile(QFile* file, WalEntry& entry);

private:
    QString         m_walDir;       ///< WAL目录
    QString         m_currentFile;   ///< 当前WAL文件名
    QFile*         m_walFile;      ///< 当前WAL文件指针
    QDataStream*   m_stream;       ///< 数据流的指针
    mutable QMutex m_mutex;        ///< 互斥锁（线程安全）

    // 禁用拷贝
    WalManager(const WalManager&);
    WalManager& operator=(const WalManager&);
};

#endif // WALMANAGER_H
