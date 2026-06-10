/**
 * @file rolemanager.h
 * @brief 角色切换（从库晋升为主库）
 */

#ifndef ROLEMANAGER_H
#define ROLEMANAGER_H

#include <QObject>
#include <QString>

class MasterReplicator;
class SlaveReplicator;
class WalSyncer;
class WalWriter;
class SessionHandler;
class WalManager;

class RoleManager : public QObject
{
    Q_OBJECT

public:
    explicit RoleManager(QObject* parent = NULL);

    void setSessionHandler(SessionHandler* handler);
    void setWalManager(WalManager* manager);
    void setWalWriter(WalWriter* writer);
    void setWalSyncer(WalSyncer* syncer);
    void setMasterReplicator(MasterReplicator** masterPtr);
    void setSlaveReplicator(SlaveReplicator** slavePtr);

    bool promoteToMaster(int replicaPort);

signals:
    void roleChanged(const QString& newRole);

private:
    SessionHandler*     m_handler;
    WalManager*         m_walManager;
    WalWriter*          m_walWriter;
    WalSyncer*          m_walSyncer;
    MasterReplicator**  m_masterPtr;
    SlaveReplicator**   m_slavePtr;
};

#endif // ROLEMANAGER_H
