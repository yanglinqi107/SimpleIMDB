/**
 * @file rolemanager.cpp
 */

#include "rolemanager.h"
#include "replication/replstate.h"
#include "replication/masterreplicator.h"
#include "replication/slaveereplicator.h"
#include "network/sessionhandler.h"
#include "wal/walsyncer.h"
#include "wal/walwriter.h"
#include "wal/walmanager.h"
#include "wal/walentry.h"
#include "common/logger.h"

RoleManager::RoleManager(QObject* parent)
    : QObject(parent)
    , m_handler(NULL)
    , m_walManager(NULL)
    , m_walWriter(NULL)
    , m_walSyncer(NULL)
    , m_masterPtr(NULL)
    , m_slavePtr(NULL)
{
}

void RoleManager::setSessionHandler(SessionHandler* handler) { m_handler = handler; }
void RoleManager::setWalManager(WalManager* manager) { m_walManager = manager; }
void RoleManager::setWalWriter(WalWriter* writer) { m_walWriter = writer; }
void RoleManager::setWalSyncer(WalSyncer* syncer) { m_walSyncer = syncer; }
void RoleManager::setMasterReplicator(MasterReplicator** masterPtr) { m_masterPtr = masterPtr; }
void RoleManager::setSlaveReplicator(SlaveReplicator** slavePtr) { m_slavePtr = slavePtr; }

bool RoleManager::promoteToMaster(int replicaPort)
{
    LOG_INFO("RoleManager: 开始晋升为主节点...");

    ReplState& state = ReplState::instance();
    qint64 newEpoch = state.incrementEpoch();
    state.setRole(REPL_ROLE_MASTER);
    state.setReadOnly(false);
    state.save();

    if (m_slavePtr != NULL && *m_slavePtr != NULL)
    {
        (*m_slavePtr)->stop();
        delete *m_slavePtr;
        *m_slavePtr = NULL;
    }

    if (m_masterPtr != NULL && *m_masterPtr == NULL)
    {
        MasterReplicator* master = new MasterReplicator(this);
        if (!master->setWalManager(m_walManager))
        {
            LOG_WARN("RoleManager: WalManager 未设置，复制快照不可用");
        }
        master->setWalManager(m_walManager);
        if (!master->start(replicaPort))
        {
            LOG_ERROR(QString("RoleManager: 启动主复制监听失败, port=%1").arg(replicaPort));
            delete master;
            return false;
        }
        if (m_walWriter != NULL)
        {
            QObject::connect(m_walWriter, SIGNAL(entryCommitted(WalEntry,qint64)),
                             master, SLOT(onWalEntryCommitted(WalEntry,qint64)),
                             Qt::QueuedConnection);
        }
        *m_masterPtr = master;
        LOG_INFO(QString("RoleManager: 主复制服务已启动, port=%1").arg(replicaPort));
    }

    if (m_handler != NULL)
    {
        m_handler->setReadOnly(false);
    }

    if (m_walSyncer != NULL)
    {
        m_walSyncer->start();
        LOG_INFO("RoleManager: WAL 同步器已启动");
    }

    LOG_INFO(QString("RoleManager: 晋升完成, epoch=%1").arg(newEpoch));
    emit roleChanged("master");
    return true;
}
