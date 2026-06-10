/**
 * @file mutex.cpp
 * @brief 线程锁封装实现
 * @author Alex (Engineer)
 * @date 2024
 */

#include "common/mutex.h"

/**
 * @brief 构造函数（自动加锁）
 * @param mutex QMutex指针
 */
Mutex::Mutex(QMutex* mutex)
    : m_mutex(mutex)
{
    if (m_mutex != NULL)
    {
        m_mutex->lock();
    }
}

/**
 * @brief 析构函数（自动解锁）
 */
Mutex::~Mutex()
{
    if (m_mutex != NULL)
    {
        m_mutex->unlock();
    }
}

/**
 * @brief 构造函数（自动加读锁）
 * @param lock QReadWriteLock指针
 */
ReadLocker::ReadLocker(QReadWriteLock* lock)
    : m_lock(lock)
{
    if (m_lock != NULL)
    {
        m_lock->lockForRead();
    }
}

/**
 * @brief 析构函数（自动解读锁）
 */
ReadLocker::~ReadLocker()
{
    if (m_lock != NULL)
    {
        m_lock->unlock();
    }
}

/**
 * @brief 构造函数（自动加写锁）
 * @param lock QReadWriteLock指针
 */
WriteLocker::WriteLocker(QReadWriteLock* lock)
    : m_lock(lock)
{
    if (m_lock != NULL)
    {
        m_lock->lockForWrite();
    }
}

/**
 * @brief 析构函数（自动解写锁）
 */
WriteLocker::~WriteLocker()
{
    if (m_lock != NULL)
    {
        m_lock->unlock();
    }
}

/**
 * @brief 构造函数
 */
Condition::Condition()
{
}

/**
 * @brief 析构函数
 */
Condition::~Condition()
{
}

/**
 * @brief 等待条件（释放锁并阻塞）
 * @param mutex 互斥锁
 */
void Condition::wait(QMutex* mutex)
{
    m_condition.wait(mutex);
}

/**
 * @brief 等待条件（带超时）
 * @param mutex 互斥锁
 * @param timeout 超时时间（毫秒）
 * @return 是否超时
 */
bool Condition::waitTimeout(QMutex* mutex, unsigned long timeout)
{
    return m_condition.wait(mutex, timeout);
}

/**
 * @brief 唤醒一个等待线程
 */
void Condition::wakeOne()
{
    m_condition.wakeOne();
}

/**
 * @brief 唤醒所有等待线程
 */
void Condition::wakeAll()
{
    m_condition.wakeAll();
}
