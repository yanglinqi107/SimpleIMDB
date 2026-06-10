/**
 * @file mutex.h
 * @brief 线程锁封装头文件
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef MUTEX_H
#define MUTEX_H

#include <QMutex>
#include <QReadWriteLock>
#include <QWaitCondition>

/**
 * @brief 互斥锁封装（RAII模式）
 * 
 * 提供QMutex的RAII封装，支持自动加锁/解锁
 */
class Mutex
{
public:
    /**
     * @brief 构造函数
     * @param mutex QMutex指针
     */
    explicit Mutex(QMutex* mutex);

    /**
     * @brief 析构函数（自动解锁）
     */
    ~Mutex();

private:
    QMutex* m_mutex;  ///< 互斥锁指针

    // 禁用拷贝
    Mutex(const Mutex&);
    Mutex& operator=(const Mutex&);
};

/**
 * @brief 读锁封装（RAII模式）
 * 
 * 用于QReadWriteLock的读操作
 */
class ReadLocker
{
public:
    /**
     * @brief 构造函数（自动加读锁）
     * @param lock QReadWriteLock指针
     */
    explicit ReadLocker(QReadWriteLock* lock);

    /**
     * @brief 析构函数（自动解读锁）
     */
    ~ReadLocker();

private:
    QReadWriteLock* m_lock;  ///< 读写锁指针

    // 禁用拷贝
    ReadLocker(const ReadLocker&);
    ReadLocker& operator=(const ReadLocker&);
};

/**
 * @brief 写锁封装（RAII模式）
 * 
 * 用于QReadWriteLock的写操作
 */
class WriteLocker
{
public:
    /**
     * @brief 构造函数（自动加写锁）
     * @param lock QReadWriteLock指针
     */
    explicit WriteLocker(QReadWriteLock* lock);

    /**
     * @brief 析构函数（自动解写锁）
     */
    ~WriteLocker();

private:
    QReadWriteLock* m_lock;  ///< 读写锁指针

    // 禁用拷贝
    WriteLocker(const WriteLocker&);
    WriteLocker& operator=(const WriteLocker&);
};

/**
 * @brief 条件变量封装
 * 
 * 封装QWaitCondition，提供更简洁的接口
 */
class Condition
{
public:
    /**
     * @brief 构造函数
     */
    Condition();

    /**
     * @brief 析构函数
     */
    ~Condition();

    /**
     * @brief 等待条件（释放锁并阻塞）
     * @param mutex 互斥锁
     */
    void wait(QMutex* mutex);

    /**
     * @brief 等待条件（带超时）
     * @param mutex 互斥锁
     * @param timeout 超时时间（毫秒）
     * @return 是否超时
     */
    bool waitTimeout(QMutex* mutex, unsigned long timeout);

    /**
     * @brief 唤醒一个等待线程
     */
    void wakeOne();

    /**
     * @brief 唤醒所有等待线程
     */
    void wakeAll();

private:
    QWaitCondition m_condition;  ///< 条件变量

    // 禁用拷贝
    Condition(const Condition&);
    Condition& operator=(const Condition&);
};

#endif // MUTEX_H
