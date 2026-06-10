/**
 * @file walmanager.cpp
 * @brief WAL管理器实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "walmanager.h"
#include "common/logger.h"
#include "common/utils.h"
#include <QDir>

/**
 * @brief 构造函数
 */
WalManager::WalManager(const QString& walDir, QObject* parent)
    : QObject(parent)
    , m_walDir(walDir)
    , m_walFile(NULL)
    , m_stream(NULL)
{
}

/**
 * @brief 析构函数
 */
WalManager::~WalManager()
{
    closeWalFile();
}

/**
 * @brief 初始化WAL管理器
 */
bool WalManager::initialize()
{
    // 创建WAL目录
    if (!Utils::createDirectory(m_walDir))
    {
        LOG_ERROR(QString("无法创建WAL目录: %1").arg(m_walDir));
        return false;
    }
    
    // 生成WAL文件名
    m_currentFile = generateWalFileName();
    
    // 打开WAL文件
    if (!openWalFile(m_currentFile))
    {
        LOG_ERROR(QString("无法打开WAL文件: %1").arg(m_currentFile));
        return false;
    }
    
    LOG_INFO(QString("WAL管理器初始化成功: %1").arg(m_currentFile));
    return true;
}

/**
 * @brief 写入WAL条目
 */
bool WalManager::writeEntry(const WalEntry& entry)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    if (m_walFile == NULL || !m_walFile->isOpen())
    {
        LOG_ERROR("WAL文件未打开");
        return false;
    }
    
    // 计算校验和
    WalEntry entryWithChecksum = entry;
    entryWithChecksum.checksum = entryWithChecksum.calculateChecksum();
    
    // 写入到文件
    if (!writeEntryToFile(entryWithChecksum, m_walFile))
    {
        LOG_ERROR("写入WAL条目失败");
        return false;
    }
    
    LOG_DEBUG(QString("写入WAL条目: %1").arg(entryWithChecksum.toString()));
    return true;
}

/**
 * @brief 读取WAL目录下所有历史文件的全部条目
 *
 * 按文件名排序（时间戳在文件名中）遍历所有 wal_*.log 文件，
 * 逐文件读取并合并，保证：
 * - 重启后能从所有历史 WAL 文件中恢复数据
 * - WALSyncer 的 checkpoint 能跨文件累计
 */
QList<WalEntry> WalManager::readAllWalFiles()
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);

    QList<WalEntry> allEntries;

    // 列出 WAL 目录下所有 wal_*.log 文件，按名称排序（时间戳顺序）
    QDir dir(m_walDir);
    QStringList filters;
    filters << "wal_*.log";
    QStringList walFiles = dir.entryList(filters, QDir::Files, QDir::Name);

    for (int i = 0; i < walFiles.size(); ++i)
    {
        QString filePath = m_walDir + "/" + walFiles.at(i);
        QFile file(filePath);
        if (!file.open(QIODevice::ReadOnly))
        {
            LOG_WARN(QString("WalManager: 读取WAL文件失败: %1").arg(filePath));
            continue;
        }

        while (!file.atEnd())
        {
            WalEntry entry;
            if (readEntryFromFile(&file, entry))
            {
                if (entry.validateChecksum())
                {
                    allEntries.append(entry);
                }
            }
            else
            {
                break;  // 文件读取完毕或出错
            }
        }

        file.close();
    }

    LOG_DEBUG(QString("WalManager: 从 %1 个WAL文件中共读取 %2 条记录")
              .arg(walFiles.size()).arg(allEntries.size()));
    return allEntries;
}

/**
 * @brief 读取所有WAL条目（仅当前文件）
 */
QList<WalEntry> WalManager::readAllEntries()
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    QList<WalEntry> entries;
    
    if (m_walFile == NULL || !m_walFile->isOpen())
    {
        LOG_ERROR("WAL文件未打开");
        return entries;
    }
    
    // 保存当前位置
    qint64 currentPos = m_walFile->pos();
    
    // 移动到文件开头
    m_walFile->seek(0);
    
    // 读取所有条目
    while (!m_walFile->atEnd())
    {
        WalEntry entry;
        if (readEntryFromFile(m_walFile, entry))
        {
            // 验证校验和
            if (entry.validateChecksum())
            {
                entries.append(entry);
            }
            else
            {
                LOG_WARN(QString("WAL条目校验和错误: %1").arg(entry.toString()));
            }
        }
        else
        {
            LOG_WARN("读取WAL条目失败，可能到达文件末尾");
            break;
        }
    }
    
    // 恢复当前位置
    m_walFile->seek(currentPos);
    
    LOG_DEBUG(QString("读取了 %1 个WAL条目").arg(entries.size()));
    return entries;
}

/**
 * @brief 读取指定表的所有WAL条目
 */
QList<WalEntry> WalManager::readEntriesByTable(const QString& tableName)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    QList<WalEntry> entries;
    
    // 读取所有条目，然后过滤
    QList<WalEntry> allEntries = readAllEntries();
    
    for (int i = 0; i < allEntries.size(); ++i)
    {
        WalEntry entry = allEntries.at(i);
        if (entry.tableName == tableName)
        {
            entries.append(entry);
        }
    }
    
    return entries;
}

/**
 * @brief 删除WAL文件
 */
bool WalManager::deleteWalFile()
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    closeWalFile();
    
    QString filePath = m_walDir + "/" + m_currentFile;
    if (QFile::exists(filePath))
    {
        if (!QFile::remove(filePath))
        {
            LOG_ERROR(QString("删除WAL文件失败: %1").arg(filePath));
            return false;
        }
        
        LOG_INFO(QString("删除WAL文件成功: %1").arg(filePath));
    }
    
    return true;
}

/**
 * @brief 轮转WAL文件
 */
bool WalManager::rotateWalFile()
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    // 关闭当前文件
    closeWalFile();
    
    // 生成新的文件名
    m_currentFile = generateWalFileName();
    
    // 打开新文件
    if (!openWalFile(m_currentFile))
    {
        LOG_ERROR(QString("轮转WAL文件失败: %1").arg(m_currentFile));
        return false;
    }
    
    LOG_INFO(QString("WAL文件轮转成功: %1").arg(m_currentFile));
    return true;
}

/**
 * @brief 获取当前WAL文件路径
 */
QString WalManager::getCurrentWalFile() const
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    return m_walDir + "/" + m_currentFile;
}

/**
 * @brief 获取WAL文件大小
 */
qint64 WalManager::getWalFileSize() const
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    if (m_walFile == NULL)
    {
        return 0;
    }
    
    return m_walFile->size();
}

/**
 * @brief 检查WAL文件是否超过指定大小
 */
bool WalManager::isWalFileExceeds(qint64 maxSize) const
{
    return getWalFileSize() > maxSize;
}

/**
 * @brief 同步WAL到磁盘
 */
bool WalManager::syncToDisk()
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    if (m_walFile == NULL || !m_walFile->isOpen())
    {
        return false;
    }
    
    return m_walFile->flush();
}

/**
 * @brief 获取WAL目录
 */
QString WalManager::getWalDir() const
{
    return m_walDir;
}

/**
 * @brief 设置WAL目录
 */
void WalManager::setWalDir(const QString& walDir)
{
    QMutexLocker locker(&m_mutex);
    Q_UNUSED(locker);
    
    m_walDir = walDir;
}

/**
 * @brief 生成新的WAL文件名
 */
QString WalManager::generateWalFileName()
{
    // 注意：Qt4 中 HH 表示 24 小时制，hh 表示 12 小时制
    QString timestamp = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
    return QString("wal_%1.log").arg(timestamp);
}

/**
 * @brief 打开WAL文件
 */
bool WalManager::openWalFile(const QString& fileName)
{
    QString filePath = m_walDir + "/" + fileName;
    
    m_walFile = new QFile(filePath);
    
    if (!m_walFile->open(QIODevice::ReadWrite | QIODevice::Append))
    {
        LOG_ERROR(QString("打开WAL文件失败: %1, error=%2")
                   .arg(filePath).arg(m_walFile->errorString()));
        delete m_walFile;
        m_walFile = NULL;
        return false;
    }
    
    m_stream = new QDataStream(m_walFile);
    m_stream->setVersion(QDataStream::Qt_4_7);
    
    return true;
}

/**
 * @brief 关闭WAL文件
 */
void WalManager::closeWalFile()
{
    if (m_stream != NULL)
    {
        delete m_stream;
        m_stream = NULL;
    }
    
    if (m_walFile != NULL)
    {
        if (m_walFile->isOpen())
        {
            m_walFile->close();
        }
        delete m_walFile;
        m_walFile = NULL;
    }
}

/**
 * @brief 写入WAL条目到文件
 */
bool WalManager::writeEntryToFile(const WalEntry& entry, QFile* file)
{
    if (file == NULL || !file->isOpen())
    {
        return false;
    }
    
    QDataStream stream(file);
    stream.setVersion(QDataStream::Qt_4_7);
    
    // 序列化WAL条目
    QByteArray data = entry.toByteArray();
    
    // 写入数据长度 + 数据
    stream << static_cast<quint32>(data.size());
    stream.writeRawData(data.constData(), data.size());
    
    return (stream.status() == QDataStream::Ok);
}

/**
 * @brief 从文件读取WAL条目
 */
bool WalManager::readEntryFromFile(QFile* file, WalEntry& entry)
{
    if (file == NULL || !file->isOpen())
    {
        return false;
    }
    
    QDataStream stream(file);
    stream.setVersion(QDataStream::Qt_4_7);
    
    // 读取数据长度
    quint32 dataSize = 0;
    stream >> dataSize;
    
    if (stream.status() != QDataStream::Ok)
    {
        return false;
    }
    
    // 读取数据
    QByteArray data;
    data.resize(dataSize);
    
    int bytesRead = stream.readRawData(data.data(), dataSize);
    if (bytesRead != static_cast<int>(dataSize))
    {
        return false;
    }
    
    // 反序列化WAL条目
    return entry.fromByteArray(data);
}
