/**
 * @file main.cpp
 * @brief SimpleIMDB 程序入口
 * @author Alex (Engineer)
 * @date 2024
 */

#include <QCoreApplication>
#include <QTextCodec>
#include <QStringList>
#include <QHostAddress>
#include <QFileInfo>
#include <QFile>
#include <QTextStream>
#include <QDir>
#include <stdlib.h>  // getenv
#include "config/config.h"
#include "common/logger.h"
#include "network/tcpserver.h"
#include "network/sessionhandler.h"
#include "sql/executor.h"
#include "replication/masterreplicator.h"
#include "replication/slaveereplicator.h"
#include "replication/failovermanager.h"
#include "replication/rolemanager.h"
#include "replication/replstate.h"
#include "replication/masterdiscovery.h"
#include "wal/walmanager.h"
#include "wal/walwriter.h"
#include "wal/walreader.h"
#include "wal/walentry.h"
#include "wal/walsyncer.h"
#include "persistence/dbconnector.h"
#include "common/utils.h"

Q_DECLARE_METATYPE(WalEntry)

/**
 * @brief 显示程序使用帮助
 */
static void showUsage()
{
    printf("SimpleIMDB - 基于Qt4的内存数据库\n");
    printf("用法:\n");
    printf("  simpleimdb [选项]\n");
    printf("\n");
    printf("选项:\n");
    printf("  -h, --help        显示此帮助信息\n");
    printf("  -v, --version     显示版本信息\n");
    printf("  -c, --config           合并额外配置文件（覆盖 default.ini 中的项）\n");
    printf("  --master               以主节点模式启动\n");
    printf("  --slave                以从节点模式启动（UDP 广播寻主）\n");
    printf("  --node-id <id>         本节点 ID（HELLO / 日志）\n");
    printf("  --port <port>          指定业务监听端口\n");
    printf("\n");
    printf("示例:\n");
    printf("  simpleimdb --master --node-id host128\n");
    printf("  simpleimdb --slave --node-id host130\n");
    printf("  simpleimdb -c /path/to/override.ini\n");
}

/**
 * @brief 按复制角色设置 Failover 默认值（主库关闭自动晋升，从/备库开启）
 */
static void applyReplicationDefaults()
{
    Config& config = Config::getInstance();
    QString mode = config.getValue("Replication", "Mode", "standalone").toString();

    if (mode == "master")
    {
        config.setValue("Failover", "EnableAutoFailover", "false");
    }
    else if (mode == "slave")
    {
        config.setValue("Failover", "EnableAutoFailover", "true");
    }
}

/**
 * @brief 显示程序版本信息
 */
static void showVersion()
{
    printf("SimpleIMDB version 1.0.0\n");
    printf("基于 Qt4.7.1 + C++98\n");
    printf("支持持久化、主从复制、自动故障切换\n");
}

/**
 * @brief 解析命令行参数
 * @param app QCoreApplication实例
 * @return 是否解析成功
 */
static bool parseArguments(QCoreApplication& app)
{
    QStringList args = app.arguments();
    Config& config = Config::getInstance();

    for (int i = 1; i < args.size(); ++i)
    {
        QString arg = args.at(i);

        if (arg == "-h" || arg == "--help")
        {
            showUsage();
            return false;
        }
        else if (arg == "-v" || arg == "--version")
        {
            showVersion();
            return false;
        }
        else if (arg == "-c" || arg == "--config")
        {
            if (i + 1 < args.size())
            {
                QString configPath = args.at(i + 1);
                if (!config.mergeFromFile(configPath))
                {
                    printf("错误: 无法合并配置文件 %s\n", configPath.toUtf8().constData());
                    return false;
                }
                ++i;
            }
            else
            {
                printf("错误: -c/--config 需要指定配置文件路径\n");
                return false;
            }
        }
        else if (arg == "--master")
        {
            config.setValue("Replication", "Mode", "master");
        }
        else if (arg == "--slave")
        {
            config.setValue("Replication", "Mode", "slave");
        }
        else if (arg == "--node-id")
        {
            if (i + 1 < args.size())
            {
                config.setValue("Replication", "NodeId", args.at(i + 1));
                ++i;
            }
            else
            {
                printf("错误: --node-id 需要指定节点 ID\n");
                return false;
            }
        }
        else if (arg == "--port")
        {
            if (i + 1 < args.size())
            {
                QString portStr = args.at(i + 1);
                bool ok = false;
                int port = portStr.toInt(&ok);
                if (ok && port > 0 && port <= 65535)
                {
                    config.setValue("Server", "Port", portStr);
                }
                else
                {
                    printf("错误: 无效的端口号 %s\n", portStr.toUtf8().constData());
                    return false;
                }
                ++i;
            }
            else
            {
                printf("错误: --port 需要指定端口号\n");
                return false;
            }
        }
        else
        {
            printf("警告: 未知参数 %s\n", arg.toUtf8().constData());
        }
    }

    applyReplicationDefaults();
    return true;
}

/**
 * @brief 主函数
 * @param argc 命令行参数个数
 * @param argv 命令行参数数组
 * @return 程序退出码
 *
 * 启动流程：
 * 1. 加载配置 → 初始化日志
 * 2. 初始化WAL管理器（WalManager + WalWriter）
 * 3. 连接商用库 → 创建WAL同步器（WalSyncer）
 * 4. 启动TCP服务器 → 创建会话处理器
 * 5. 桥接WalWriter到SqlExecutor（写操作自动记录WAL）
 * 6. 从WAL恢复内存数据（recoverFromWal）
 * 7. 启动WAL同步器（后台线程）
 * 8. 进入事件循环
 *
 * 数据一致性保证：
 * - 内存表：WAL恢复后与WAL文件完全一致
 * - 商用库：通过WALSyncer从WAL同步，最终一致
 * - 宕机恢复：内存表从WAL重放，商用库从checkpoint继续
 */
int main(int argc, char *argv[])
{
    // 创建Qt应用程序实例
    QCoreApplication app(argc, argv);
    app.setApplicationName("SimpleIMDB");
    app.setApplicationVersion("1.0.0");

    // 设置字符编码为GBK（运行环境编码）
    QTextCodec::setCodecForTr(QTextCodec::codecForName("GBK"));
    QTextCodec::setCodecForCStrings(QTextCodec::codecForName("GBK"));
    QTextCodec::setCodecForLocale(QTextCodec::codecForName("GBK"));

    // 可执行文件就在 IMDB/ 目录下，直接使用该目录作为基准
    QString appDir = QCoreApplication::applicationDirPath();
    QDir baseDir(appDir);

    // 加载默认配置
    QString configPath = baseDir.absoluteFilePath("config/default.ini");
    Config::getInstance().loadFromFile(configPath);

    // 切换工作目录到 IMDB/ 根目录
    // 这样配置文件中的相对路径 (./wal, ./data/) 都能正确解析
    if (!QDir::setCurrent(baseDir.absolutePath()))
    {
        printf("警告: 无法切换工作目录到 %s\n", baseDir.absolutePath().toUtf8().constData());
    }

    // 解析命令行参数
    if (!parseArguments(app))
    {
        return 0;
    }

    // 初始化日志模块
    Logger& logger = Logger::getInstance();
    QString logLevel = Config::getInstance().getValue("Log", "Level", "INFO").toString();
    logger.setLevel(Logger::stringToLevel(logLevel));

    QString logFile = Config::getInstance().getValue("Log", "File", "logs/simpleimdb.log").toString();
    // 确保日志目录存在
    QString logDirPath = baseDir.absoluteFilePath("logs");
    Utils::createDirectory(logDirPath);
    // log 文件路径转为绝对路径
    logFile = baseDir.absoluteFilePath(logFile);
    logger.setLogFile(logFile);

    LOG_INFO("SimpleIMDB 启动中...");
    LOG_INFO(QString("版本: 1.0.0, Qt版本: %1").arg(qVersion()));

    // 获取服务器配置（命令行已覆盖 default.ini 中的同名项）
    int port = Config::getInstance().getValue("Server", "Port", "3306").toInt();
    QString mode = Config::getInstance().getValue("Replication", "Mode", "standalone").toString();
    QString nodeId = Config::getInstance().getValue("Replication", "NodeId", "node1").toString();
    int replicaPort = Config::getInstance().getValue("Replication", "ReplicaPort", "3307").toInt();
    int masterBusinessPort = Config::getInstance().getValue("Replication", "MasterPort", "3306").toInt();
    QString discoveredMasterHost;
    bool autoPromotedFromDiscovery = false;

    // 从库：UDP 广播寻主；连续 N 次无应答则自动升主
    if (mode == "slave")
    {
        int discoveryPort = Config::getInstance().getValue("Replication", "DiscoveryPort", "3308").toInt();
        int attempts = Config::getInstance().getValue("Replication", "DiscoveryAttempts", "5").toInt();
        int intervalMs = Config::getInstance().getValue("Replication", "DiscoveryIntervalMs", "1000").toInt();

        if (MasterDiscovery::findMaster(discoveredMasterHost, masterBusinessPort, replicaPort,
                                        discoveryPort, attempts, intervalMs, nodeId))
        {
            LOG_INFO(QString("从库: 广播发现主库 %1").arg(discoveredMasterHost));
        }
        else
        {
            LOG_WARN(QString("从库: 广播 %1 次未发现主库，自动升主").arg(attempts));
            mode = "master";
            autoPromotedFromDiscovery = true;
            Config::getInstance().setValue("Replication", "Mode", "master");
            applyReplicationDefaults();
        }
    }

    LOG_INFO(QString("运行模式: %1, 监听端口: %2").arg(mode).arg(port));

    qRegisterMetaType<WalEntry>("WalEntry");

    QString walDirConfig = Config::getInstance().getValue("WAL", "Dir", "./data/wal").toString();
    ReplState& replState = ReplState::instance();
    replState.setDataDir(walDirConfig);
    replState.setNodeId(nodeId);
    replState.setRoleFromString(mode);
    replState.load();

    if (autoPromotedFromDiscovery)
    {
        replState.incrementEpoch();
        replState.save();
        LOG_INFO(QString("无可用主库，已自动升主, epoch=%1").arg(replState.epoch()));
    }

    // ========== 阶段1: 初始化WAL管道 ==========
    bool enableWal = Config::getInstance().getValue("WAL", "EnableWAL", "true").toBool();
    QString walDir = Config::getInstance().getValue("WAL", "Dir", "./wal").toString();
    int flushInterval = Config::getInstance().getValue("WAL", "FlushInterval", "1000").toInt();

    WalManager* walManager = NULL;
    WalWriter*  walWriter  = NULL;

    if (enableWal)
    {
        LOG_INFO("初始化WAL管道...");

        walManager = new WalManager(walDir, &app);
        if (!walManager->initialize())
        {
            LOG_FATAL(QString("WAL管理器初始化失败, 目录: %1").arg(walDir));
            delete walManager;
            return 1;
        }

        walWriter = new WalWriter(&app);
        walWriter->setWalManager(walManager);
        walWriter->setFlushInterval(flushInterval);
        walWriter->start();

        LOG_INFO(QString("WAL管道就绪: 目录=%1, 刷盘间隔=%2ms")
                  .arg(walDir).arg(flushInterval));
    }
    else
    {
        LOG_WARN("WAL已禁用，写操作不会持久化到WAL文件");
    }

    // ========== 阶段2: 初始化商用库连接 + WAL同步器 ==========
    bool enablePersistence = Config::getInstance().getValue("Storage", "EnablePersistence", "true").toBool();

    // 从环境变量 RDBMS 解析数据库类型
    const char* rdbmsEnv = getenv("RDBMS");
    RdbmsType rdbmsType = RDBMS_ORACLE;  // 默认 Oracle
    if (rdbmsEnv != NULL)
    {
        QString rdbmsVal = QString(rdbmsEnv).trimmed().toLower();
        if (rdbmsVal == "dmbase")
        {
            rdbmsType = RDBMS_DM;
        }
        else if (rdbmsVal == "jcbase")
        {
            rdbmsType = RDBMS_MYSQL;
        }
    }

    // 读取数据库连接参数
    QString dbHost     = Config::getInstance().getValue("Database", "Host",     "localhost").toString();
    int     dbPort     = Config::getInstance().getValue("Database", "Port",     "1521").toInt();
    QString dbUser     = Config::getInstance().getValue("Database", "User",     "system").toString();
    QString dbPassword = Config::getInstance().getValue("Database", "Password", "").toString();
    QString dbName     = Config::getInstance().getValue("Database", "DbName",   "orcl").toString();

    int syncInterval = Config::getInstance().getValue("WAL", "SyncInterval", "1000").toInt();

    DbConnector* dbConnector = NULL;
    WalSyncer*   walSyncer   = NULL;

    if (enablePersistence)
    {
        LOG_INFO("初始化商用库连接...");

        dbConnector = new DbConnector("simpleimdb_persist", &app);
        if (!dbConnector->open(QString("simpleimdb"),  // 连接标识
                               rdbmsType,
                               dbHost, dbPort, dbUser, dbPassword, dbName))
        {
            LOG_ERROR(QString("商用库连接失败 [%1]: host=%2, port=%3, db=%4, 程序继续运行但商用库同步不可用")
                      .arg(QString(rdbmsType == RDBMS_DM ? "DM" : (rdbmsType == RDBMS_MYSQL ? "MySQL" : "Oracle")))
                      .arg(dbHost).arg(dbPort).arg(dbName));
            // 商用库连接失败不阻止启动，WAL同步器会自动重试
        }
        else
        {
            LOG_INFO(QString("商用库连接成功 [%1]: host=%2, port=%3, db=%4")
                     .arg(dbConnector->dbTypeName()).arg(dbHost).arg(dbPort).arg(dbName));
        }

        // 创建WAL同步器
        if (enableWal && dbConnector != NULL)
        {
            walSyncer = new WalSyncer(&app);
            walSyncer->setWalManager(walManager);
            walSyncer->setDbConnector(dbConnector);
            walSyncer->setCheckInterval(syncInterval);
            walSyncer->setCheckpointFile(walDir + "/.checkpoint");
            // 注意：WalSyncer线程先不启动，等内存恢复完成后再启动
            LOG_INFO(QString("WAL同步器就绪: 同步间隔=%1ms").arg(syncInterval));
        }
    }

    // ========== 阶段3: 启动TCP服务器 + 会话处理器 ==========
    TcpServer* server = new TcpServer();
    if (!server->listen(QHostAddress::Any, port))
    {
        LOG_FATAL(QString("无法监听端口 %1: %2").arg(port).arg(server->errorString()));
        delete server;
        return 1;
    }

    LOG_INFO(QString("服务器已启动，监听端口 %1").arg(port));

    // 创建会话处理器（桥接 TCP 消息 → SQL 引擎）
    SessionHandler* handler = new SessionHandler(server, &app);

    // 桥接WalWriter到SqlExecutor
    if (walWriter != NULL)
    {
        handler->setWalWriter(walWriter);
        LOG_INFO("WalWriter 已桥接到 SqlExecutor");
    }

    // 桥接DbConnector / WalSyncer 到 SqlExecutor（用于 LOAD_FROM_DB 等）
    if (dbConnector != NULL)
    {
        handler->getExecutor()->setDbConnector(dbConnector);
    }
    if (walSyncer != NULL)
    {
        handler->getExecutor()->setWalSyncer(walSyncer);
    }

    if (mode == "slave")
    {
        handler->setReadOnly(true);
        LOG_INFO("从库模式: 业务端口只读");
    }

    // ========== 阶段4: 从WAL恢复内存数据 ==========
    if (enableWal && walManager != NULL)
    {
        LOG_INFO("开始从WAL恢复内存数据...");

        WalReader reader;
        reader.setWalManager(walManager);

        if (!handler->getExecutor()->recoverFromWal(&reader))
        {
            LOG_ERROR("从WAL恢复数据失败");
            // 恢复失败不阻止启动，内存表为空
        }

        QList<WalEntry> allWal = walManager->readAllWalFiles();
        if (mode == "master" && replState.nextSeq() <= allWal.size())
        {
            replState.setNextSeq(static_cast<qint64>(allWal.size()) + 1);
            replState.save();
        }
        if (mode == "slave" && replState.lastAppliedSeq() == 0 && !allWal.isEmpty())
        {
            replState.setLastAppliedSeq(static_cast<qint64>(allWal.size()));
            replState.save();
        }
    }

    // P1: WAL为空时，尝试从商用库恢复（从库走主库复制，避免本地 WAL 与 checkpoint 错位）
    if (mode != "slave"
        && handler->getExecutor()->getTableCount() == 0
        && dbConnector != NULL)
    {
        LOG_INFO("WAL无数据，尝试从商用库恢复...");
        int count = handler->getExecutor()->recoverFromCommercialDb(dbConnector);
        if (count > 0)
        {
            LOG_INFO(QString("从商用库恢复了 %1 张表").arg(count));

            // 等待 WalWriter 异步队列落盘后再读条数，避免 checkpoint 落后于实际 WAL
            if (walWriter != NULL)
            {
                walWriter->flushPending(5000);
            }

            QList<WalEntry> allEntries = walManager->readAllWalFiles();
            QString checkpointPath = walDir + "/.checkpoint";
            if (WalSyncer::writeCheckpointFile(checkpointPath, allEntries.size()))
            {
                LOG_INFO(QString("WAL checkpoint已更新: %1 条（商用库已有数据，WalSyncer 将跳过同步）")
                         .arg(allEntries.size()));
            }
        }
    }

    // ========== 阶段5: 启动WAL同步器（主库/单机；从库晋升后再启动） ==========
    if (walSyncer != NULL && mode != "slave")
    {
        walSyncer->start();
        LOG_INFO("WAL同步器线程已启动（商用库异步同步中）");
    }
    else if (mode == "slave")
    {
        LOG_INFO("从库模式: 暂不启动 WAL 同步器，晋升为主库后启动");
    }

    // ========== 阶段6: 启动主从复制 + 故障切换 ==========
    MasterReplicator* masterReplicator = NULL;
    SlaveReplicator*  slaveReplicator  = NULL;
    FailoverManager*  failoverManager  = NULL;
    RoleManager*      roleManager      = new RoleManager(&app);

    roleManager->setSessionHandler(handler);
    roleManager->setWalManager(walManager);
    roleManager->setWalWriter(walWriter);
    roleManager->setWalSyncer(walSyncer);
    roleManager->setMasterReplicator(&masterReplicator);
    roleManager->setSlaveReplicator(&slaveReplicator);

    if (mode == "master")
    {
        LOG_INFO("启动主节点复制服务...");
        masterReplicator = new MasterReplicator(&app);
        masterReplicator->setWalManager(walManager);
        if (walSyncer != NULL)
        {
            masterReplicator->setWalSyncer(walSyncer);
            QObject::connect(walSyncer, SIGNAL(checkpointUpdated(int)),
                             masterReplicator, SLOT(onWalCheckpointUpdated(int)),
                             Qt::QueuedConnection);
        }
        if (!masterReplicator->start(replicaPort))
        {
            LOG_FATAL(QString("启动主节点复制服务失败，端口: %1").arg(replicaPort));
            delete masterReplicator;
            delete server;
            return 1;
        }
        if (walWriter != NULL)
        {
            QObject::connect(walWriter, SIGNAL(entryCommitted(WalEntry,qint64)),
                             masterReplicator, SLOT(onWalEntryCommitted(WalEntry,qint64)),
                             Qt::QueuedConnection);
        }
        LOG_INFO(QString("主节点复制服务启动成功，监听端口: %1").arg(replicaPort));
    }
    else if (mode == "slave")
    {
        LOG_INFO("启动从节点复制服务...");
        slaveReplicator = new SlaveReplicator(&app);
        slaveReplicator->setSqlExecutor(handler->getExecutor());
        slaveReplicator->setWalWriter(walWriter);
        slaveReplicator->setWalManager(walManager);
        if (enableWal)
        {
            slaveReplicator->setCheckpointFile(walDir + "/.checkpoint");
        }
        if (discoveredMasterHost.isEmpty())
        {
            LOG_FATAL("从库: 未发现主库地址，无法启动复制");
            delete slaveReplicator;
            delete server;
            return 1;
        }

        if (!slaveReplicator->start(discoveredMasterHost, static_cast<quint16>(replicaPort)))
        {
            LOG_WARN(QString("从节点暂未连上主复制端口 %1:%2，后台重连中")
                     .arg(discoveredMasterHost).arg(replicaPort));
        }
        else
        {
            LOG_INFO(QString("从节点已连接主复制端口: %1:%2")
                     .arg(discoveredMasterHost).arg(replicaPort));
        }

        bool enableFailover = Config::getInstance().getValue("Failover", "EnableAutoFailover", "true").toBool();
        if (enableFailover)
        {
            failoverManager = new FailoverManager(&app);
            failoverManager->configureSlave(discoveredMasterHost, masterBusinessPort, replicaPort);
            failoverManager->setSlaveReplicator(slaveReplicator);
            failoverManager->setRoleManager(roleManager);
            failoverManager->setReplicaPort(replicaPort);

            int checkInterval = Config::getInstance().getValue("Failover", "CheckInterval", "2000").toInt();
            int heartbeatTimeout = Config::getInstance().getValue("Failover", "HeartbeatTimeout", "5000").toInt();
            int failureCount = Config::getInstance().getValue("Failover", "FailureDetectionCount", "3").toInt();
            int cooldownMs = Config::getInstance().getValue("Failover", "FailoverCooldownMs", "15000").toInt();
            qint64 maxLag = Config::getInstance().getValue("Failover", "MaxReplicationLag", "1000").toLongLong();

            failoverManager->startDetection(checkInterval, heartbeatTimeout,
                                            failureCount, cooldownMs, maxLag);

            QObject::connect(slaveReplicator, SIGNAL(masterConnected()),
                             failoverManager, SLOT(onReplicationConnected()));
            QObject::connect(slaveReplicator, SIGNAL(masterDisconnected()),
                             failoverManager, SLOT(onReplicationDisconnected()));
            QObject::connect(slaveReplicator, SIGNAL(walEntryApplied(qint64)),
                             failoverManager, SLOT(onWalEntryApplied(qint64)));
        }
    }

    // ========== 阶段7: 进入事件循环 ==========
    LOG_INFO("===== SimpleIMDB 启动完成 =====");
    LOG_INFO(QString("WAL: %1 | 商用库: %2 | 复制模式: %3")
              .arg(enableWal ? "ON" : "OFF")
              .arg(dbConnector != NULL && dbConnector->isOpen()
                   ? dbConnector->dbTypeName() : QString("OFF"))
              .arg(mode));

    int ret = app.exec();

    // 清理资源
    if (failoverManager != NULL)
    {
        failoverManager->stopDetection();
    }
    if (slaveReplicator != NULL)
    {
        slaveReplicator->stop();
        delete slaveReplicator;
    }
    if (masterReplicator != NULL)
    {
        masterReplicator->stop();
        delete masterReplicator;
    }
    if (walSyncer != NULL)
    {
        walSyncer->stop();
    }
    if (walWriter != NULL)
    {
        walWriter->stop();
    }
    if (dbConnector != NULL)
    {
        dbConnector->close();
    }
    delete server;

    LOG_INFO("SimpleIMDB 已关闭");

    return ret;
}
