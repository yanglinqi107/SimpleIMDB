/**
 * @file utils.h
 * @brief 工具函数头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef UTILS_H
#define UTILS_H

#include <QString>
#include <QStringList>
#include <QDateTime>

/**
 * @brief 错误码定义
 */
enum ErrorCode
{
    // 通用错误 (0-99)
    ERR_SUCCESS           = 0,    ///< 成功
    ERR_UNKNOWN           = 1,    ///< 未知错误
    ERR_INVALID_PARAM     = 2,    ///< 无效参数
    ERR_OUT_OF_MEMORY    = 3,    ///< 内存不足
    ERR_TIMEOUT           = 4,    ///< 超时
    ERR_NOT_IMPLEMENTED  = 5,    ///< 未实现

    // 配置错误 (100-199)
    ERR_CONFIG_NOT_FOUND  = 100,  ///< 配置文件未找到
    ERR_CONFIG_PARSE      = 101,  ///< 配置解析错误
    ERR_CONFIG_MISSING    = 102,  ///< 配置项缺失

    // 网络错误 (200-299)
    ERR_NETWORK_BIND      = 200,  ///< 端口绑定失败
    ERR_NETWORK_LISTEN    = 201,  ///< 监听失败
    ERR_NETWORK_CONNECT   = 202,  ///< 连接失败
    ERR_NETWORK_TIMEOUT   = 203,  ///< 网络超时
    ERR_NETWORK_DISCONNECT = 204,  ///< 连接断开

    // SQL错误 (300-399)
    ERR_SQL_PARSE         = 300,  ///< SQL解析错误
    ERR_SQL_SYNTAX        = 301,  ///< SQL语法错误
    ERR_SQL_TABLE_EXISTS  = 302,  ///< 表已存在
    ERR_SQL_TABLE_NOT_FOUND = 303, ///< 表未找到
    ERR_SQL_COLUMN_NOT_FOUND = 304, ///< 列未找到
    ERR_SQL_INSERT_FAILED = 305,  ///< 插入失败
    ERR_SQL_UPDATE_FAILED = 306,  ///< 更新失败
    ERR_SQL_DELETE_FAILED = 307,  ///< 删除失败
    ERR_SQL_SELECT_FAILED = 308,  ///< 查询失败
    ERR_SQL_EXECUTE_FAILED = 309,  ///< SQL执行失败（通用）

    // 存储错误 (400-499)
    ERR_STORAGE_FULL      = 400,  ///< 存储已满
    ERR_STORAGE_IO        = 401,  ///< 存储IO错误
    ERR_STORAGE_CHECKSUM  = 402,  ///< 校验和错误

    // 复制错误 (500-599)
    ERR_REPL_NOT_MASTER   = 500,  ///< 不是主节点
    ERR_REPL_NOT_SLAVE    = 501,  ///< 不是从节点
    ERR_REPL_SYNC_FAILED  = 502,  ///< 同步失败
    ERR_REPL_FAILOVER     = 503,  ///< 故障切换错误

    // WAL错误 (600-699)
    ERR_WAL_WRITE         = 600,  ///< WAL写入错误
    ERR_WAL_READ          = 601,  ///< WAL读取错误
    ERR_WAL_CHECKSUM      = 602   ///< WAL校验错误
};

/**
 * @brief 工具函数类（静态方法）
 */
class Utils
{
public:
    /**
     * @brief 获取错误码描述
     * @param code 错误码
     * @return 错误描述字符串
     */
    static QString getErrorString(int code);

    /**
     * @brief 分割字符串
     * @param str 待分割字符串
     * @param delimiter 分隔符
     * @return 分割后的字符串列表
     */
    static QStringList splitString(const QString& str, char delimiter);

    /**
     * @brief 连接字符串列表
     * @param list 字符串列表
     * @param delimiter 分隔符
     * @return 连接后的字符串
     */
    static QString joinString(const QStringList& list, const QString& delimiter);

    /**
     * @brief 转义字符串（用于SQL）
     * @param str 原始字符串
     * @return 转义后的字符串
     */
    static QString escapeString(const QString& str);

    /**
     * @brief 生成唯一ID
     * @return 唯一ID字符串
     */
    static QString generateUniqueId();

    /**
     * @brief 获取当前时间戳（毫秒）
     * @return 时间戳
     */
    static qint64 getCurrentTimestamp();

    /**
     * @brief 格式化文件大小
     * @param bytes 字节数
     * @return 格式化后的字符串（如 "1.5 MB"）
     */
    static QString formatFileSize(qint64 bytes);

    /**
     * @brief 检查文件名是否合法
     * @param fileName 文件名
     * @return 是否合法
     */
    static bool isValidFileName(const QString& fileName);

    /**
     * @brief 获取文件扩展名
     * @param filePath 文件路径
     * @return 扩展名（不含点号）
     */
    static QString getFileExtension(const QString& filePath);

    /**
     * @brief 创建目录（递归）
     * @param dirPath 目录路径
     * @return 是否成功
     */
    static bool createDirectory(const QString& dirPath);

    /**
     * @brief 计算CRC32校验和
     * @param data 数据指针
     * @param length 数据长度
     * @return CRC32校验和
     */
    static quint32 calculateCRC32(const char* data, int length);
};

#endif // UTILS_H
