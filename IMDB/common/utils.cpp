/**
 * @file utils.cpp
 * @brief 工具函数实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "utils.h"
#include <QDir>
#include <QCryptographicHash>
#include <QTextStream>

// CRC32查找表
static quint32 crc32Table[256];

// 初始化CRC32查找表
static void initCRC32Table()
{
    static bool initialized = false;
    if (initialized)
    {
        return;
    }
    
    for (int i = 0; i < 256; ++i)
    {
        quint32 crc = i;
        for (int j = 0; j < 8; ++j)
        {
            if (crc & 1)
            {
                crc = (crc >> 1) ^ 0xEDB88320;
            }
            else
            {
                crc >>= 1;
            }
        }
        crc32Table[i] = crc;
    }
    
    initialized = true;
}

/**
 * @brief 获取错误码描述
 * @param code 错误码
 * @return 错误描述字符串
 */
QString Utils::getErrorString(int code)
{
    switch (code)
    {
    case ERR_SUCCESS:
        return "成功";
    case ERR_UNKNOWN:
        return "未知错误";
    case ERR_INVALID_PARAM:
        return "无效参数";
    case ERR_OUT_OF_MEMORY:
        return "内存不足";
    case ERR_TIMEOUT:
        return "超时";
    case ERR_NOT_IMPLEMENTED:
        return "未实现";

    case ERR_CONFIG_NOT_FOUND:
        return "配置文件未找到";
    case ERR_CONFIG_PARSE:
        return "配置解析错误";
    case ERR_CONFIG_MISSING:
        return "配置项缺失";

    case ERR_NETWORK_BIND:
        return "端口绑定失败";
    case ERR_NETWORK_LISTEN:
        return "监听失败";
    case ERR_NETWORK_CONNECT:
        return "连接失败";
    case ERR_NETWORK_TIMEOUT:
        return "网络超时";
    case ERR_NETWORK_DISCONNECT:
        return "连接断开";

    case ERR_SQL_PARSE:
        return "SQL解析错误";
    case ERR_SQL_SYNTAX:
        return "SQL语法错误";
    case ERR_SQL_TABLE_EXISTS:
        return "表已存在";
    case ERR_SQL_TABLE_NOT_FOUND:
        return "表未找到";
    case ERR_SQL_COLUMN_NOT_FOUND:
        return "列未找到";
    case ERR_SQL_INSERT_FAILED:
        return "插入失败";
    case ERR_SQL_UPDATE_FAILED:
        return "更新失败";
    case ERR_SQL_DELETE_FAILED:
        return "删除失败";
    case ERR_SQL_SELECT_FAILED:
        return "查询失败";

    case ERR_STORAGE_FULL:
        return "存储已满";
    case ERR_STORAGE_IO:
        return "存储IO错误";
    case ERR_STORAGE_CHECKSUM:
        return "校验和错误";

    case ERR_REPL_NOT_MASTER:
        return "不是主节点";
    case ERR_REPL_NOT_SLAVE:
        return "不是从节点";
    case ERR_REPL_SYNC_FAILED:
        return "同步失败";
    case ERR_REPL_FAILOVER:
        return "故障切换错误";

    case ERR_WAL_WRITE:
        return "WAL写入错误";
    case ERR_WAL_READ:
        return "WAL读取错误";
    case ERR_WAL_CHECKSUM:
        return "WAL校验错误";

    default:
        return QString("未知错误码: %1").arg(code);
    }
}

/**
 * @brief 分割字符串
 * @param str 待分割字符串
 * @param delimiter 分隔符
 * @return 分割后的字符串列表
 */
QStringList Utils::splitString(const QString& str, char delimiter)
{
    return str.split(delimiter, QString::KeepEmptyParts);
}

/**
 * @brief 连接字符串列表
 * @param list 字符串列表
 * @param delimiter 分隔符
 * @return 连接后的字符串
 */
QString Utils::joinString(const QStringList& list, const QString& delimiter)
{
    return list.join(delimiter);
}

/**
 * @brief 转义字符串（用于SQL）
 * @param str 原始字符串
 * @return 转义后的字符串
 */
QString Utils::escapeString(const QString& str)
{
    QString result = str;
    result.replace("'", "''");
    result.replace("\\", "\\\\");
    return result;
}

/**
 * @brief 生成唯一ID
 * @return 唯一ID字符串
 */
QString Utils::generateUniqueId()
{
    // 使用时间戳 + 随机数生成唯一ID
    QDateTime now = QDateTime::currentDateTime();
    quint64 timestamp = now.toMSecsSinceEpoch();
    int random = qrand() % 10000;
    
    return QString("%1%2").arg(timestamp).arg(random, 4, 10, QChar('0'));
}

/**
 * @brief 获取当前时间戳（毫秒）
 * @return 时间戳
 */
qint64 Utils::getCurrentTimestamp()
{
    QDateTime now = QDateTime::currentDateTime();
    return now.toMSecsSinceEpoch();
}

/**
 * @brief 格式化文件大小
 * @param bytes 字节数
 * @return 格式化后的字符串
 */
QString Utils::formatFileSize(qint64 bytes)
{
    const qint64 KB = 1024;
    const qint64 MB = 1024 * KB;
    const qint64 GB = 1024 * MB;
    
    if (bytes < KB)
    {
        return QString("%1 B").arg(bytes);
    }
    else if (bytes < MB)
    {
        return QString("%1 KB").arg(bytes / (double)KB, 0, 'f', 2);
    }
    else if (bytes < GB)
    {
        return QString("%1 MB").arg(bytes / (double)MB, 0, 'f', 2);
    }
    else
    {
        return QString("%1 GB").arg(bytes / (double)GB, 0, 'f', 2);
    }
}

/**
 * @brief 检查文件名是否合法
 * @param fileName 文件名
 * @return 是否合法
 */
bool Utils::isValidFileName(const QString& fileName)
{
    if (fileName.isEmpty())
    {
        return false;
    }
    
    // 检查非法字符
    QString invalidChars = "\\/:*?\"<>|";
    for (int i = 0; i < invalidChars.length(); ++i)
    {
        if (fileName.contains(invalidChars.at(i)))
        {
            return false;
        }
    }
    
    return true;
}

/**
 * @brief 获取文件扩展名
 * @param filePath 文件路径
 * @return 扩展名（不含点号）
 */
QString Utils::getFileExtension(const QString& filePath)
{
    int dotIndex = filePath.lastIndexOf('.');
    if (dotIndex == -1 || dotIndex == filePath.length() - 1)
    {
        return QString();
    }
    return filePath.mid(dotIndex + 1);
}

/**
 * @brief 创建目录（递归）
 * @param dirPath 目录路径
 * @return 是否成功
 */
bool Utils::createDirectory(const QString& dirPath)
{
    QDir dir;
    if (dir.exists(dirPath))
    {
        return true;
    }
    return dir.mkpath(dirPath);
}

/**
 * @brief 计算CRC32校验和
 * @param data 数据指针
 * @param length 数据长度
 * @return CRC32校验和
 */
quint32 Utils::calculateCRC32(const char* data, int length)
{
    initCRC32Table();
    
    quint32 crc = 0xFFFFFFFF;
    for (int i = 0; i < length; ++i)
    {
        quint8 byte = static_cast<quint8>(data[i]);
        crc = (crc >> 8) ^ crc32Table[(crc ^ byte) & 0xFF];
    }
    
    return crc ^ 0xFFFFFFFF;
}
