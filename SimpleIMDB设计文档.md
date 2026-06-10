# SimpleIMDB 设计文档

> **版本**：v2.1.0
> **日期**：2026-06-03
> **技术栈**：Qt 4.7.1 · C++98 · GCC 4.4.7

---

## 目录

1. [项目概述](#1-项目概述)
2. [仓库目录结构](#2-仓库目录结构)
3. [系统架构全景](#3-系统架构全景)
4. [启动流程（main.cpp）](#4-启动流程maincpp)
5. [配置管理模块（Config）](#5-配置管理模块config)
6. [公共模块（Common）](#6-公共模块common)
7. [存储层（Storage）](#7-存储层storage)
8. [SQL 层](#8-sql-层)
9. [网络层（Network）](#9-网络层network)
10. [WAL 模块](#10-wal-模块)
11. [持久化模块（Persistence）](#11-持久化模块persistence)
12. [主从复制模块（Replication）](#12-主从复制模块replication)
13. [管道协议详解](#13-管道协议详解)
14. [GUI 客户端](#14-gui-客户端)
15. [命令行参数与运行时行为](#15-命令行参数与运行时行为)
16. [配置说明](#16-配置说明)
17. [编译与运行](#17-编译与运行)
18. [已知限制与设计约束](#18-已知限制与设计约束)

---

## 1. 项目概述

SimpleIMDB 是基于 **Qt4 + C++98** 构建的内存数据库项目。由三部分组成：

| 组件 | 目录 | 可执行文件 | 作用 |
|------|------|-----------|------|
| 服务端 | `IMDB/` | `simpleimdb` | 内存库引擎 + WAL 持久化 + 商用库同步 + 主从复制 |
| 桌面客户端 | `gui/` | `simpleimdb_gui` | 图形化增删改查操作内存表 |
| 测试工具 | `tests/` | Python 脚本 | TCP 回归测试、持久化验证 |

### 1.1 设计理念

SimpleIMDB 遵循三条核心设计原则：

1. **内存表是运行时主存储**
   - 所有读写操作先在 `MemoryTable`（内存中的哈希表 + B-Tree 索引）完成
   - 成功后异步写入 WAL，不阻塞主流程
   - 商用库（Oracle/达梦/MySQL）通过后台线程 `WalSyncer` 最终一致同步

2. **WAL 是持久化的真相源（Source of Truth）**
   - 宕机后 `recoverFromWal()` 从 WAL 文件重放所有操作恢复内存数据
   - 商用库是 WAL 的订阅者，由 `WalSyncer` 周期性批量同步
   - 商用库连接失败不阻断业务——进程可正常启动和运行，仅同步功能暂时不可用

3. **商用库故障不阻断业务**
   - `DbConnector` 支持断线自动重连（`ensureConnection()`）
   - 商用库不可用时，写操作仍正常执行（内存 + WAL 双写成功即返回）
   - `WalSyncer` 在商用库恢复后通过 checkpoint 机制继续同步

### 1.2 id 列约定

| 位置 | 行为 |
|------|------|
| `executor.cpp` `PCMD_CREATE` | 过滤用户传入的 `id` 列，自动 prepend `id` + `STRING:256` |
| `Record` 默认构造函数 | 未指定 id 时 `Utils::generateUniqueId()` 自动生成唯一 ID |
| `buildRecordFromFields()` | 协议字段 `id=xxx` 调用 `record->setId()` 设置 |
| `WalSyncer::createTableInDb()` | 商用库建表时跳过用户 id，统一加内核 `"id" VARCHAR2(256) PRIMARY KEY` |
| GUI `MainWindow` | 表头不显示 id 列；`RowIdRole`（`Qt::UserRole+1`）保存内部 id 用于提交修改 |

`CREATE` 成功响应中的列数为**用户列数量**（不含系统自动追加的 id）：

```text
CREATE|users|name:STRING:256|age:INT
→ +OK|Table created: users (2 columns)   # 仅 name、age，不含 id
```

### 1.3 技术约束

- C++98 标准：无 C++11 特性（lambda、auto、nullptr 等均不可用），连接 ID 使用 `int`（非 `qintptr`）
- 服务端与 GUI 运行时字符编码为 **GBK**（`main.cpp` / `gui/main.cpp` 设置 `QTextCodec::setCodecForCStrings()`）
- `QVariantMap` 在 Qt4 中为 `QMap<QString, QVariant>`
- WAL 二进制序列化使用 `QDataStream::Qt_4_7` 协议版本
- 商用库类型由环境变量 **`RDBMS`** 决定，非配置文件项

---

## 2. 仓库目录结构

```
SimpleIMDB/
├── README.md                         # 项目说明
├── SimpleIMDB设计文档.md              # 本文档
├── SimpleIMDB测试指南.md              # 测试指南
├── DELIVERY_REPORT.md                # 历史交付文档
├── QA_Test_Report.md                 # QA 测试报告
├── Regression_Test_Report.md         # 回归测试报告
│
├── IMDB/                             # ───── 服务端工程 ─────
│   ├── main.cpp                      # 入口：完整的 7 阶段启动流程
│   ├── simpleimdb.pro                # Qt 工程文件
│   ├── Makefile                      # qmake 生成
│   ├── build.sh                      # GBK 转码 + 编译脚本（编译后清 logs/ data/）
│   ├── encode_converter.py           # 编码转换工具
│   ├── simpleimdb                    # 编译产物（DESTDIR = IMDB/）
│   │
│   ├── config/
│   │   ├── config.h /.cpp            # 单例配置管理，QSettings INI 格式
│   │   └── default.ini               # 默认配置文件（启动时加载）
│   │
│   ├── common/
│   │   ├── logger.h /.cpp            # 分级日志（DEBUG~FATAL），文件轮转
│   │   ├── mutex.h /.cpp             # RAII 锁封装（QMutexLocker）
│   │   ├── utils.h /.cpp             # 工具函数、错误码、generateUniqueId()
│   │   └── datatypes.h               # QVariantMapList = QList<QVariantMap>
│   │
│   ├── network/
│   │   ├── tcpserver.h /.cpp         # 封装 QTcpServer，管理多客户端连接
│   │   ├── tcpsocket.h /.cpp         # 封装 QTcpSocket，粘连包处理
│   │   ├── protocol.h /.cpp          # 旧版 | 分隔协议，响应格式化
│   │   ├── protocolparser.h /.cpp    # 管道协议解析器（17 种命令）
│   │   └── sessionhandler.h /.cpp    # 会话处理器：双协议路由（SQL + 管道）
│   │
│   ├── sql/
│   │   ├── query.h /.cpp             # SqlQuery（SQL 查询结构）、SqlResult（结果结构）
│   │   ├── sqlparser.h /.cpp         # 简易 SQL 解析器（标准 SQL 语法子集）
│   │   └── executor.h /.cpp          # SQL 执行器（双入口：SQL + 管道协议）
│   │
│   ├── storage/
│   │   ├── record.h /.cpp            # 记录类：QVariantMap 字段存储 + WAL 序列化
│   │   ├── index.h /.cpp             # B-Tree 索引（QMap 实现）
│   │   └── memorytable.h /.cpp       # 内存表：QHash 主存储 + CRUD + 类型校验
│   │
│   ├── wal/
│   │   ├── walentry.h /.cpp          # WAL 条目：二进制格式 + CRC32 校验
│   │   ├── walmanager.h /.cpp        # WAL 文件管理器：创建、轮转、多文件读取
│   │   ├── walwriter.h /.cpp         # WAL 异步写入线程（QThread + QQueue）
│   │   ├── walreader.h /.cpp         # WAL 读取器
│   │   └── walsyncer.h /.cpp         # WAL→商用库 同步线程（checkpoint 断点续传）
│   │
│   ├── persistence/
│   │   ├── dbconnector.h /.cpp       # 商用库连接封装（Oracle/达梦/MySQL）
│   │   ├── asyncwriter.h /.cpp       # 异步写入器
│   │   ├── healthchecker.h /.cpp     # 商用库健康探测
│   │   └── writeoperation.h /.cpp    # 写操作数据结构
│   │
│   ├── replication/
│   │   ├── replicator.h /.cpp           # 复制器基类
│   │   ├── masterreplicator.h /.cpp     # 主库复制器（监听 :3307，推送 WAL）
│   │   ├── slaveereplicator.h /.cpp     # 从库复制器（连接主库，接收 WAL）
│   │   ├── failovermanager.h /.cpp      # 故障检测与自动晋升
│   │   ├── rolemanager.h /.cpp          # 角色切换（从→主）
│   │   ├── replstate.h /.cpp            # 复制元数据（epoch/seq）
│   │   ├── replprotocol.h /.cpp         # 复制线协议（REPL/CTRL 帧）
│   │   ├── masterdiscovery.h /.cpp      # UDP 主库发现（广播寻主/应答）
│   │
│   ├── obj/                          # 编译中间文件（生成）
│   ├── moc/                          # Qt MOC 生成文件
│   ├── logs/                         # 运行时日志（按 [Log] File）
│   └── data/wal/                     # WAL 文件目录 + .checkpoint + replication/repl.meta
│
├── gui/                              # ───── GUI 客户端工程 ─────
│   ├── main.cpp                      # 入口：QApplication + GBK 编码
│   ├── mainwindow.h /.cpp            # 主窗口 + CreateTableDialog
│   ├── imdbclient.h /.cpp            # TCP 客户端（管道协议专用）
│   ├── SimpleIMDB_GUI.pro            # Qt 工程文件
│   ├── Makefile
│   ├── build.sh                      # 编译脚本（不删 data）
│   ├── encode_converter.py           # 编码转换工具
│   ├── simpleimdb_gui                # 编译产物
│   ├── obj/
│   └── moc/
│
└── tests/                            # ───── 测试工具 ─────
    ├── test_client.py                # TCP 交互式测试客户端（SQL 为主）
    ├── test_basic.sql                # SQL 批量回归脚本
    └── test_persistence.py           # WAL 重启半自动测试
```

**说明：**
- 服务端源文件：30 个 `.cpp` + 29 个 `.h` + 1 个 `datatypes.h`（来自 `simpleimdb.pro`）
- GUI 源文件：3 个 `.cpp` + 2 个 `.h`（来自 `SimpleIMDB_GUI.pro`）
- `CreateTableDialog` 定义在 `gui/mainwindow.h`，无独立文件
- 从库复制器文件名为 `slaveereplicator`（非 `slavereplicator`）

---

## 3. 系统架构全景

### 3.1 运行时拓扑

```
  simpleimdb_gui ──┐
  test_client.py ──┼── TCP :3306（业务端口）
  telnet/nc ───────┘
                   │
                   ▼
         ┌─────────────────┐
         │  SessionHandler  │  ← 双协议识别与路由
         │  （消息→SQL引擎）  │
         ├────────┬────────┤
         ▼                 ▼
  ProtocolParser      SqlParser      ← 协议解析层
  （管道协议）         （SQL）
         │                 │
         └──────┬──────────┘
                ▼
         ┌─────────────┐
         │ SqlExecutor  │            ← 核心执行引擎
         │  双入口：     │
         │  execute()   │            ← SQL 入口
         │  executeCommand() │       ← 管道入口
         └──┬───┬───┬───┘
            │   │   │
     ┌──────┼───┼───┼──────────────────┐
     ▼      ▼   ▼   ▼                  ▼
  MemoryTable  │   │             DbConnector
  （内存主存储）│   │             （Oracle/DM/MySQL）
              │   │                  ▲
              ▼   ▼                  │
          WalWriter            WalSyncer
          （异步写WAL）         （WAL→商用库）
              │                  │
              ▼                  ▼
         data/wal/*.log    .checkpoint
              │
              ▼
        MasterReplicator（主库推送）
              │
              ▼ TCP :3307（复制端口）
        SlaveReplicator（从库接收）
              │
              ▼
        SqlExecutor::applyWalEntry()
```

### 3.2 线程模型

SimpleIMDB 使用 **4 个线程**，各司其职。以下是精确到源码级别的线程职责与通信机制：

#### 3.2.1 线程拓扑总图

```mermaid
flowchart TB
    subgraph CLIENT["外部"]
        GUI["GUI / test_client<br/>（TCP 客户端）"]
    end

    subgraph MAIN["主线程 (Qt Event Loop)"]
        direction LR
        TCPServer["QTcpServer<br/>监听 :3306"]
        SH["SessionHandler<br/>双协议路由"]
        PP["ProtocolParser<br/>（管道）"]
        SP["SqlParser<br/>（SQL）"]
        SE["SqlExecutor<br/>双入口分发"]
        MT["MemoryTable<br/>QHash + QMap"]
        MR["MasterReplicator<br/>监听 :3307"]
        FM["FailoverManager<br/>QTimer 定时探测"]
        TCPServer --> SH
        SH --> PP
        SH --> SP
        PP --> SE
        SP --> SE
        SE --> MT
    end

    subgraph WW_THREAD["WalWriter 线程 (QThread)"]
        WW_QUEUE["跨线程队列<br/>QWaitCondition 阻塞等待"]
        WW_BATCH["批量写 WAL<br/>flushToDisk()"]
        WW_QUEUE --> WW_BATCH
    end

    subgraph WS_THREAD["WalSyncer 线程 (QThread)"]
        WS_POLL["定时轮询<br/>msleep(1000ms)"]
        WS_READ["readAll() 读取 WAL"]
        WS_SYNC["逐条同步到商用库<br/>Oracle / DM / MySQL"]
        WS_CKPT["saveCheckpoint()<br/>.checkpoint 文件"]
        WS_POLL --> WS_READ
        WS_READ --> WS_SYNC
        WS_SYNC --> WS_CKPT
    end

    subgraph SLAVE["从库 (另一台机器)"]
        SR["SlaveReplicator<br/>TCP readyRead 事件驱动"]
        SR_APPLY["SqlExecutor<br/>applyWalEntry()"]
        SR --> SR_APPLY
    end

    subgraph DB["商用库"]
        DB_INST["Oracle / DM / MySQL"]
    end

    GUI -- "TCP :3306" --> TCPServer
    SE -- "enqueueEntry() + wakeOne()" --> WW_QUEUE
    WW_BATCH -- "entryCommitted 信号<br/>（每条 WAL 落盘后）" --> MR
    WW_BATCH -- "写入" --> WAL_FILES["WAL 文件<br/>data/wal/*.log"]
    WAL_FILES -- "readAll() 扫描" --> WS_READ
    WW_BATCH -- "entryCommitted 信号<br/>（从库侧写 WAL）" --> SR
    WS_SYNC -- "同步写入<br/>MERGE / REPLACE" --> DB_INST
    WS_SYNC -- "checkpointUpdated 信号<br/>（事务提交后）" --> MR
    MR -- "REPL 帧推送<br/>TCP :3307" --> SR
    SR -- "ACK 应答<br/>（seq 确认）" --> MR
    FM -- "TCP PING/PONG<br/>探测主库 :3306" --> TCPServer
    FM -- "晋升触发<br/>连续失败 3 次后" --> ROLE["RoleManager<br/>promoteToMaster()"]
```

#### 3.2.2 线程职责与唤醒机制速查

| 线程 | 所在文件 | 唤醒方式 | 核心循环 | 职责 |
|------|---------|---------|---------|------|
| **主线程** | `main.cpp` | Qt 事件循环 (`exec()`) | `QCoreApplication::exec()` | 客户端请求处理 + MemoryTable CRUD + 主从复制推送 + 故障检测 |
| **WalWriter** | `wal/walwriter.cpp:151` | **信号驱动 + 定时兜底** | `QWaitCondition::wait(&m_mutex, m_flushInterval)` | 异步批量写 WAL 文件；每条落盘后 `emit entryCommitted(entry, seq)` |
| **WalSyncer** | `wal/walsyncer.cpp:168` | **纯定时轮询** | `msleep(m_checkIntervalMs)` | 定期扫描 WAL → 批量同步到商用库；提交后 `emit checkpointUpdated(syncedCount)` |
| **HealthChecker** | `persistence/healthchecker.cpp` | 定时轮询 | QThread `run()` 内循环 | 商用库心跳探测，更新连接状态 |

> **关键区别**：
> - **WalWriter 是信号驱动的**：主线程调用 `enqueueEntry()` → `wakeOne()` 立即唤醒写入线程，**不等到定时器到期**。定时器只是兜底（确保即使没有新条目也定期 fsync）。
> - **WalSyncer 是纯定时轮询**：休眠 `m_checkIntervalMs`（默认 1000ms）后扫描 WAL，不依赖任何信号唤醒。WAL 文件内容的变更是由 `WalWriter` 写入的，`WalSyncer` 通过重新 `readAll()` 发现新条目。
> - **主从复制是信号链驱动的**：`WalWriter::entryCommitted` → `MasterReplicator::onWalEntryCommitted` → 推 REPL 帧到所有从库。从库接收也是事件驱动的（`QTcpSocket::readyRead`）。
> - **故障切换是定时器驱动的**：`FailoverManager` 用 `QTimer` 定时 TCP PING 主库业务端口。

#### 3.2.3 客户端请求完整路径（主线程）

```
GUI/test_client ──TCP:3306──► QTcpServer (主线程事件循环)
                                    │
                          newConnection() 信号
                                    │
                                    ▼
                            SessionHandler
                           (双协议识别路由)
                           ┌──────┴──────┐
                           ▼              ▼
                    ProtocolParser    SqlParser
                    (管道协议)        (SQL 协议)
                           │              │
                           └──────┬───────┘
                                  ▼
                            SqlExecutor
                      ┌───────┴────────┐
                      │  双入口分发     │
                      │  execute()     │ ← SQL 入口
                      │  executeCommand│ ← 管道入口
                      └───────┬────────┘
                              │
                    ┌─────────┼──────────┐
                    ▼         ▼          ▼
              MemoryTable   Index     WalWriter
              (内存读写)   (索引维护)  .enqueueEntry()
                    │                    │
                    │               WalEntry 入队
                    │               wakeOne() 唤醒
                    │                    │
                    ▼                    ▼
              返回结果给客户端      WalWriter 线程异步写盘
              (同线程同步返回)      (跨线程异步落盘)
```

**关键点**：客户端请求的**全链路都在主线程完成**（解析 → 执行 → 读写内存表 → 返回结果），只有 WAL 落盘是跨线程异步的。`enqueueEntry()` 仅将 `WalEntry` 推入队列 + `wakeOne()` 唤醒写入线程，不阻塞客户端请求。

#### 3.2.4 WalWriter 线程运行流程

```
WalWriter::run()                              // wal/walwriter.cpp:151
│
└─ while (!m_stopped)
      │
      ├─ QMutexLocker lock(&m_mutex)
      │
      ├─ while (m_queue.isEmpty() && !m_stopped)
      │      └─ m_condition.wait(&m_mutex, m_flushInterval)
      │              │
      │              ├─ 被 enqueueEntry()→wakeOne() 唤醒  ← 主线程有新 WAL 条目
      │              └─ 超时唤醒 (默认 1000ms)            ← 定期刷盘兜底
      │
      ├─ 批量出队 (最多 m_maxBatchSize=100 条)
      │
      ├─ writeBatch(batch)                           // :232
      │      │
      │      └─ for each WalEntry:
      │            ├─ WalManager::writeEntry(entry)   // 写 WAL 文件
      │            ├─ ReplState::allocateSeq()        // 分配序列号
      │            ├─ ReplState::save()               // 持久化 seq 到 repl.meta
      │            └─ emit entryCommitted(entry, seq) // ★ 跨线程信号 → 主线程
      │                                                 → MasterReplicator::onWalEntryCommitted()
      │
      └─ flushToDisk()                               // :259
             └─ WalManager::syncToDisk()              // fsync 强制落盘
```

**时序关键点**：每条 WAL 的 `entryCommitted` 信号在 **fsync 之前** 发射（`writeBatch()` 循环内逐条 emit，然后 `flushToDisk()` 统一刷盘）。这意味着主库复制推送可能在 fsync 前就发出了——这是设计上的选择，优先降低复制延迟。

#### 3.2.5 WalSyncer 线程运行流程（商用库同步）

```
WalSyncer::run()                                  // wal/walsyncer.cpp:168
│
├─ loadCheckpoint()                               // 从 .checkpoint 文件恢复进度
│
└─ while (!m_stopped)
      │
      ├─ msleep(m_checkIntervalMs)                // ★ 纯定时轮询，默认 1000ms
      │                                             // 不依赖任何信号/条件变量
      │
      ├─ QList<WalEntry> all = m_reader->readAll() // 重新读取全部 WAL 文件
      │
      ├─ if (all.size() <= m_syncedCount) continue // 无新条目，跳过
      │
      ├─ m_connector->ensureConnection()           // 商用库断线重连
      │      └─ 失败 → emit syncError() → continue  // 条目不丢失，下次重试
      │
      ├─ beginTransaction()                        // 开启商用库事务
      │
      └─ for (i = m_syncedCount; i < all.size(); i++)
            │
            ├─ entry.validateChecksum()            // CRC32 校验
            │
            ├─ switch (entry.operation)
            │      ├─ WAL_CREATE       → createTableInDb()
            │      ├─ WAL_DROP         → dropTableInDb()        // 幂等：IF EXISTS
            │      ├─ WAL_INSERT       → syncRecord()           // MERGE/REPLACE
            │      ├─ WAL_UPDATE       → syncRecord()           // 幂等 upsert
            │      ├─ WAL_DELETE       → executeDeleteById()
            │      ├─ WAL_SET_PK       → ALTER TABLE DROP/ADD PK
            │      ├─ WAL_CREATE_INDEX → CREATE INDEX
            │      └─ default          → skip
            │
            └─ 失败 → break (回滚本批次，下次重试)
      │
      ├─ commitTransaction()                        // 提交事务
      │      │
      │      ├─ m_syncedCount += synced             // 推进已同步计数
      │      ├─ saveCheckpoint()                    // 写 .checkpoint 文件
      │      └─ emit checkpointUpdated(count)       // ★ 跨线程信号 → 主线程
      │                                               → MasterReplicator::onWalCheckpointUpdated()
      │
      └─ 失败 → rollbackTransaction()               // 事务回滚，下次重试
```

**关键设计决策**：
- `WalSyncer` **不订阅 WalWriter 信号**，而是采用**定期全量扫描** WAL 文件。这保证了即使 WAL 文件在两次扫描之间被轮转，也不会遗漏条目。
- 同步失败**不丢弃条目**：未成功同步的条目保留在 WAL 中，下次循环重试。
- **事务边界**：一批新条目一个事务，全部成功才提交。任何一条失败即回滚整批。

#### 3.2.6 主从复制数据推送链路

```
  WalWriter 线程                    主线程 (Qt Event Loop)
  ──────────────                    ─────────────────────
  emit entryCommitted ─── 信号 ──► MasterReplicator::onWalEntryCommitted()
  (entry, seq)                          │
                                        ├─ ReplProtocol::encodeRepl(seq, epoch, entry)
                                        │
                                        └─ syncData(line)
                                              │
                                              └─ for each slave socket:
                                                    socket->write(REPL 帧 + "\n")
                                                        │
                                                        │  TCP :3307
                                                        ▼
                                              SlaveReplicator (从库主线程)
                                              ──────────────────────────
                                              onReadyRead() → processLines()
                                                   │
                                                   ├─ handleReplMessage()
                                                   │      └─ SqlExecutor::applyWalEntry()
                                                   │            ├─ 写入 MemoryTable
                                                   │            └─ WalWriter::enqueueEntry()
                                                   │                  (从库也写 WAL)
                                                   │
                                                   └─ sendAck(seq) → 主库

  WalSyncer 线程                    主线程 (Qt Event Loop)
  ──────────────                    ─────────────────────
  emit checkpointUpdated ── 信号 ─► MasterReplicator::onWalCheckpointUpdated()
  (syncedCount)                          │
                                         └─ broadcastCheckpoint(syncedCount)
                                               │
                                               └─ for each slave socket:
                                                     socket->write(CHECKPOINT 帧 + "\n")
                                                         │
                                                         ▼
                                               SlaveReplicator::handleCheckpoint()
                                                    └─ applyWalCheckpoint()
                                                         更新从库 checkpoint
```

**链路总结**：
| 数据流 | 触发方式 | 线程边界 | 从 → 主 |
|--------|---------|---------|---------|
| WAL 条目推送 | `entryCommitted` 信号 | WalWriter 线程 → 主线程 | 主库每次落盘即推送 |
| Checkpoint 广播 | `checkpointUpdated` 信号 | WalSyncer 线程 → 主线程 | 商用库事务提交后广播 |
| 从库应答 (ACK) | TCP `readyRead` 信号 | 主线程内部 | 从库 → 主库 |
| 从库 HELLO | 连接建立时 | TCP 事件 | 从库 → 主库（快照补发） |

#### 3.2.7 FailoverManager 故障检测流程（仅从库侧）

```
FailoverManager                             // failovermanager.cpp
│
├─ m_checkTimer (QTimer, 主线程)
│      └─ 每 checkIntervalMs (默认 2000ms) 触发
│
└─ onCheckTimeout()                          // :53 (timer slot)
      │
      ├─ probeMasterBusinessPort()           // TCP 连接主库 :3306
      │      │
      │      ├─ 发送 "PING\n"
      │      ├─ 等待 "PONG" (超时 timeoutMs)
      │      │
      │      ├─ PONG 收到 → resetFailureCount()
      │      │             emit masterProbeOk()
      │      │
      │      └─ 超时/PONG 未收到 → incrementFailure()
      │                            emit masterProbeFailed()
      │
      └─ if (m_failureCount >= m_maxFailures)  // 连续失败 N 次 (默认 3)
            │
            └─ tryAutoPromote()
                  │
                  ├─ 冷却检查: now - m_lastPromoteMs < m_cooldownMs → 跳过
                  │
                  ├─ epoch 检查: 主库 epoch > 当前从库 epoch → 跳过
                  │
                  ├─ 复制滞后检查: lastAppliedSeq + maxLag < masterLastSeq → 跳过
                  │
                  └─ 全部通过 → RoleManager::promoteToMaster()
                                 ├─ epoch++
                                 ├─ 停止 SlaveReplicator
                                 ├─ 启动 MasterReplicator (:3307)
                                 ├─ 解除 SqlExecutor 只读模式
                                 ├─ 启动 WalSyncer (商用库同步)
                                 └─ 启动 MasterDiscoveryResponder (UDP 应答)
```

**默认参数**（来自 `config/default.ini` `[Replication]` 节）：

| 参数 | 默认值 | 含义 |
|------|--------|------|
| `CheckInterval` | 2000ms | 故障检测间隔 |
| `FailureDetectionCount` | 3 | 连续失败次数阈值 |
| `CooldownPeriod` | 10000ms | 晋升冷却时间（防抖动） |
| `MaxLag` | 1000000 | 最大允许复制滞后（seq 差距） |

实际检测到主库故障并触发晋升的时间 ≈ `2000ms × 3 = 6s`。 |

### 3.3 端口分配

| 端口 | 默认值 | 用途 |
|------|--------|------|
| 3306 | `[Server] Port` | 业务端口：GUI / 测试客户端连接 |
| 3307 | `[Replication] ReplicaPort` | 复制端口：主库监听、从库连接 |
| 3308 | `[Replication] DiscoveryPort` | 主库发现 UDP 端口（从库广播寻主） |

---

## 4. 启动流程（main.cpp）

`IMDB/main.cpp` 按以下阶段依次初始化，共 10 个步骤：

### 阶段 0：环境准备

```cpp
// 1. 解析命令行参数
//    --master / --slave / --node-id / --port / -c config.ini

// 2. 加载配置
QDir::setCurrent(QCoreApplication::applicationDirPath());  // 工作目录 = IMDB/
Config::getInstance().loadFromFile("config/default.ini");
// 若指定 -c，则 Config::mergeFromFile() 覆盖合并

// 3. 命令行参数覆盖 ini 配置
//    --master → Mode=master
//    --slave  → Mode=slave
//    --node-id → NodeId
//    --port   → Port
```

### 阶段 1：初始化日志

```cpp
Logger::getInstance().setLogFile(Config::getValue("Log", "File"));
Logger::getInstance().setLevel(Config::getValue("Log", "Level"));
```

### 阶段 2：初始化 WAL

```cpp
if (Config::getValue("WAL", "EnableWAL", true).toBool()) {
    QString walDir = Config::getValue("WAL", "Dir", "./data/wal");
    WalManager* walManager = new WalManager(walDir);
    WalWriter* walWriter = new WalWriter();
    walWriter->setWalManager(walManager);
    walWriter->setFlushInterval(Config::getValue("WAL", "FlushInterval", 1000).toInt());
    walWriter->start();  // 启动异步写入线程
}
```

### 阶段 3：连接商用库

```cpp
QString rdbmsEnv = qgetenv("RDBMS");  // 环境变量决定数据库类型
RdbmsType dbType = RDBMS_ORACLE;       // 默认 Oracle
if (rdbmsEnv == "dmbase") dbType = RDBMS_DM;
else if (rdbmsEnv == "jcbase") dbType = RDBMS_MYSQL;

DbConnector* dbConnector = new DbConnector("simpleimdb");
bool dbOk = dbConnector->open(dbPath, dbType, host, port, user, password, dbName);
// 即使 dbOk=false，进程继续运行

// 创建 WalSyncer（暂不 start），设置 WalManager + DbConnector
WalSyncer* walSyncer = new WalSyncer();
walSyncer->setWalManager(walManager);
walSyncer->setDbConnector(dbConnector);
walSyncer->setCheckpointFile("data/wal/.checkpoint");
```

### 阶段 4：启动 TCP 服务器 + SessionHandler

```cpp
TcpServer* tcpServer = new TcpServer();
int port = Config::getValue("Server", "Port", 3306).toInt();
tcpServer->listen(QHostAddress::Any, port);

SessionHandler* sessionHandler = new SessionHandler(tcpServer);
SqlExecutor* executor = sessionHandler->getExecutor();
executor->setWalWriter(walWriter);
executor->setDbConnector(dbConnector);
executor->setWalSyncer(walSyncer);
```

### 阶段 5：WAL 恢复

```cpp
WalReader* walReader = new WalReader(walManager);
executor->recoverFromWal(walReader);
// 恢复流程（详见 §10.5）：
// 1. 读取所有 WAL 条目
// 2. 第一轮：处理 WAL_CREATE 建表
// 3. 第二轮：重放数据（校验 CRC32）+ SET_PK/CREATE_INDEX
// 4. 第三轮：处理 WAL_DROP 删表
```

### 阶段 6：商用库恢复（WAL 为空时）

```cpp
if (executor->getTableCount() == 0) {
    executor->recoverFromCommercialDb(dbConnector);
    // 从商用库读取所有表数据回内存，并写入 WAL
}
```

### 阶段 7：启动 WalSyncer

```cpp
if (mode != "slave") {
    walSyncer->setCheckInterval(Config::getValue("WAL", "SyncInterval", 1000).toInt());
    walSyncer->start();  // 启动 WAL→商用库 同步线程
}
// slave 模式下不启动 WalSyncer（晋升为主后才启动）
```

### 阶段 8：启动主从复制

**master 模式：**
```cpp
MasterReplicator* masterRepl = new MasterReplicator();
masterRepl->setWalManager(walManager);
masterRepl->setWalSyncer(walSyncer);
masterRepl->start(replicaPort);  // 监听 TCP :3307

// 信号连接
connect(walWriter, SIGNAL(entryCommitted(WalEntry,qint64)),
        masterRepl, SLOT(onWalEntryCommitted(WalEntry,qint64)));
connect(walSyncer, SIGNAL(checkpointUpdated(int)),
        masterRepl, SLOT(onWalCheckpointUpdated(int)));
```

**slave 模式：**
```cpp
// 1. UDP 广播寻主
MasterDiscovery::findMaster(masterHost, masterBusinessPort, replicaPort,
                             discoveryPort, discoveryAttempts, intervalMs, nodeId);
// 无应答则自动升主

// 2. 连接主库复制端口
SlaveReplicator* slaveRepl = new SlaveReplicator();
slaveRepl->setSqlExecutor(executor);
slaveRepl->setWalWriter(walWriter);
slaveRepl->setWalManager(walManager);
slaveRepl->start(masterHost, replicaPort);
executor->setReadOnly(true);  // 从库只读
```

### 阶段 9：故障切换（slave 模式）

```cpp
if (mode == "slave" && autoFailover) {
    FailoverManager* failover = new FailoverManager();
    failover->configureSlave(masterHost, masterBusinessPort, replicaPort);
    failover->setSlaveReplicator(slaveRepl);
    failover->setRoleManager(roleManager);
    failover->startDetection(checkInterval, timeout, maxFailures, cooldown, maxLag);

    // 信号连接
    connect(slaveRepl, SIGNAL(masterConnected()), failover, SLOT(onReplicationConnected()));
    connect(slaveRepl, SIGNAL(masterDisconnected()), failover, SLOT(onReplicationDisconnected()));
}
```

### 阶段 10：进入事件循环

```cpp
app.exec();
```

---

## 5. 配置管理模块（Config）

### 5.1 设计

`Config` 是**单例模式**，使用双重检查锁定（Double-Checked Locking）保证线程安全。底层基于 `QSettings` 读写 INI 格式配置文件。

```cpp
// config.h 关键声明
class Config {
public:
    static Config& getInstance();         // 单例
    bool loadFromFile(const QString& path);    // 加载配置
    bool mergeFromFile(const QString& path);   // 覆盖合并（不删已有项）
    QVariant getValue(const QString& section, const QString& key,
                      const QVariant& defaultValue = QVariant()) const;
    void setValue(const QString& section, const QString& key, const QVariant& value);
    QStringList getSection(const QString& section) const;
};
```

### 5.2 加载顺序

1. `loadFromFile("config/default.ini")` — 始终加载
2. 若指定 `-c extra.ini` → `mergeFromFile("extra.ini")` — 覆盖合并
3. 命令行参数（`--master`、`--slave`、`--port`、`--node-id`）覆盖 ini 值

---

## 6. 公共模块（Common）

### 6.1 Logger（日志模块）

单例模式，支持五级日志（`LOG_DEBUG`、`LOG_INFO`、`LOG_WARN`、`LOG_ERROR`、`LOG_FATAL`）。

```cpp
// logger.h 宏定义
#define LOG_DEBUG(msg)  Logger::getInstance().log(LOG_DEBUG, msg)
#define LOG_INFO(msg)   Logger::getInstance().log(LOG_INFO,  msg)
#define LOG_WARN(msg)   Logger::getInstance().log(LOG_WARN,  msg)
#define LOG_ERROR(msg)  Logger::getInstance().log(LOG_ERROR, msg)
#define LOG_FATAL(msg)  Logger::getInstance().log(LOG_FATAL, msg)
```

**关键实现细节：**
- 日志消息格式：`[时间戳] [级别] 消息`
- 自动文件轮转：文件超过 10MB（`m_maxFileSize`）时备份旧文件并创建新文件
- 线程安全：`QMutex` 保护写操作

### 6.2 Utils（工具函数）

```cpp
class Utils {
public:
    static QString generateUniqueId();        // 生成唯一 ID（基于 QDateTime + 随机数）
    static QString joinString(const QStringList& parts, const QChar& sep);
    static QStringList splitString(const QString& str, const QChar& sep);
};
```

### 6.3 DataTypes

```cpp
// datatypes.h
typedef QList<QVariantMap> QVariantMapList;
```

---

## 7. 存储层（Storage）

### 7.1 Record（记录类）

`Record` 是 SimpleIMDB 的核心数据单元，每条记录包含一个唯一 ID 和若干字段。

**字段存储结构：**

```cpp
class Record {
    QString     m_id;           // 唯一标识符（自动生成或外部指定）
    QVariantMap m_fields;       // 字段名 → 值的映射
    QDateTime   m_createTime;   // 创建时间
    QDateTime   m_updateTime;   // 最后修改时间
};
```

**序列化格式（QDataStream，版本 Qt_4_7）：**

```
| 字段         | 类型         | 说明     |
|-------------|-------------|----------|
| m_id        | QString     | 记录 ID  |
| fieldCount  | quint32     | 字段数量  |
| key1        | QString     | 字段名 1  |
| value1      | QVariant    | 字段值 1  |
| ...         | ...         | 重复      |
| m_createTime| QDateTime   | 创建时间  |
| m_updateTime| QDateTime   | 更新时间  |
```

**关键方法：**
- `toByteArray()` / `fromByteArray()` — 二进制序列化/反序列化（WAL 使用）
- `toString()` / `fromString()` — 文本序列化（`id;col1=val1;col2=val2`）
- `getId()` / `setId()` — ID 管理
- `getField()` / `setField()` / `hasField()` / `getFields()` — 字段操作

### 7.2 Index（B-Tree 索引）

基于 `QMap<QString, QStringList>` 实现，QMap 本身就是红黑树（B-Tree 的一种）。

```cpp
class Index {
    QString m_column;                        // 索引列名
    QMap<QString, QStringList> m_index;      // 列值 → 记录ID列表
    //    key: "Tom" → values: ["id_001", "id_003", "id_007"]
};
```

**关键操作：**

| 方法 | 时间复杂度 | 功能 |
|------|-----------|------|
| `addEntry(key, recordId)` | O(log N) | 添加索引条目 |
| `removeEntry(key, recordId)` | O(log N) | 移除索引条目 |
| `find(key)` | O(log N) | 精确查找，返回 ID 列表 |
| `rangeFind(from, to)` | O(log N + K) | 范围查找（利用 QMap 有序性） |
| `prefixFind(prefix)` | O(log N + K) | 前缀查找（`key.startsWith(prefix)`） |

### 7.3 MemoryTable（内存表）

内存表是 `Record` 的容器，提供完整的 CRUD 操作。

**内部结构：**

```cpp
class MemoryTable {
    QString                         m_tableName;   // 表名
    QHash<QString, Record*>         m_records;     // 主存储：id → Record*
    QHash<QString, Index*>          m_indexes;     // 索引：列名 → Index*
    QString                         m_primaryKey;  // 业务主键列名
    QMap<QString, QString>          m_columnTypes; // 列类型：colName → "TYPE:LEN"
};
```

**关键 CRUD 操作：**

| 方法 | 说明 |
|------|------|
| `insertRecord(Record*)` | 哈希表插入；id 冲突返回 false；自动维护所有索引 |
| `findRecordById(id)` | O(1) 哈希查找 |
| `updateRecord(Record*)` | 按 id 更新现有字段；自动更新索引 |
| `deleteRecordById(id)` | O(1) 删除；自动清理索引 |
| `scanRecords(where)` | 全表扫描 + WHERE 过滤（`col=val AND col2=val2`） |
| `scanRecordsRange(col, from, to)` | 按索引列范围扫描 |
| `scanRecordsIn(col, values)` | 按索引列 IN 集合扫描 |
| `getAllRecords()` | 返回所有记录 |
| `upsertRecord(Record*, pkCol)` | 按业务主键执行 INSERT 或 UPDATE |
| `setPrimaryKey(col)` | 设置业务主键，立即为现有数据创建索引 |
| `createIndex(col)` | 为指定列创建 B-Tree 索引 |
| `setColumnTypes(QMap)` | 设置列类型映射（用于校验） |
| `validateValue(col, val)` | 校验值是否符合列类型定义 |

**类型校验支持的列类型：**
- `STRING:N` — 字符串，最大长度 N（如 `STRING:256`）
- `INT` — 整数
- `FLOAT` — 浮点数
- `TIMESTAMP` — 时间戳

---

## 8. SQL 层

### 8.1 数据结构

```cpp
struct SqlQuery {
    SqlOperation operation;     // SQL_UNKNOWN/SQL_INSERT/SQL_SELECT/SQL_UPDATE/
                                // SQL_DELETE/SQL_CREATE/SQL_DROP/SQL_SHOW
    QString      tableName;     // 表名
    QStringList  columns;       // 列名列表（INSERT 的列名 / CREATE 的列定义）
    QVariantList values;        // 值列表
    QString      whereClause;   // WHERE 子句（完整字符串）
    QStringList  orderBy;       // ORDER BY 子句
    int          limit;         // LIMIT（-1=无限制）
};
```

```cpp
struct SqlResult {
    bool           success;       // 是否成功
    int            errorCode;     // 错误码
    QString        errorMessage;  // 错误消息
    QString        message;       // 成功消息
    QVariantMapList rows;         // SELECT 结果行
    int            affectedRows;  // INSERT/UPDATE/DELETE 影响行数
};
```

### 8.2 SqlParser（SQL 解析器）

解析标准 SQL 语法子集，生成 `SqlQuery` 结构体。

**支持的 SQL 语句格式：**

| 操作 | 语法示例 |
|------|---------|
| CREATE TABLE | `CREATE TABLE t (c1, c2)` |
| INSERT | `INSERT INTO t (c1, c2) VALUES (v1, v2)` |
| SELECT | `SELECT * FROM t WHERE c1=v1` |
| UPDATE | `UPDATE t SET c1=v1 WHERE c2=v2` |
| DELETE | `DELETE FROM t WHERE c1=v1` |
| DROP TABLE | `DROP TABLE t` |
| SHOW TABLES | `SHOW TABLES` |

**解析流程：**
1. 判断 SQL 操作类型（通过关键字匹配）
2. 提取表名（FROM / INTO / TABLE 之后）
3. 提取列名列表（括号中的内容）
4. 提取值列表（VALUES 之后）
5. 提取 WHERE 子句（=、AND 分离的条件）

### 8.3 SqlExecutor（SQL 执行器）

`SqlExecutor` 是 SimpleIMDB 的**核心执行引擎**，提供两个入口：

| 入口 | 函数签名 | 响应格式 | 用途 |
|------|---------|---------|------|
| SQL | `execute(SqlQuery, SqlResult)` | `OK\|...` / `ERROR\|...` | 标准 SQL 客户端 |
| 管道 | `executeCommand(cmd, table, ...)` | `+OK\|...` / `-ERR\|...` / `+ROWS\|n...` | GUI / 程序化客户端 |

**SQL 入口执行流程（以 INSERT 为例）：**

```cpp
bool SqlExecutor::executeInsert(const SqlQuery& query, SqlResult& result) {
    // 1. 查找内存表
    MemoryTable* table = findTable(query.tableName);
    if (!table) return error("Table not found");

    // 2. 构建 Record
    Record* record = buildRecord(query);
    if (!record) return error("Failed to build record");

    // 3. 写入内存（内存库是主）
    if (!table->insertRecord(record)) {
        delete record;
        return error("Insert failed (duplicate ID?)");
    }

    // 4. 异步写 WAL（不阻塞）
    writeWalEntry(WAL_INSERT, query.tableName, record->toByteArray());

    result.setSuccess("Inserted 1 row");
    return true;
}
```

**写操作的 WAL 记录规则：**
- 先改内存，成功后再写 WAL
- 写 WAL 使用 `writeWalEntry()`，内部通过 `WalWriter::enqueueEntry()` 异步入队
- 若 `WalWriter` 未设置或处于 WAL 重放中（`m_replayingWal`），跳过 WAL 写入
- 商用库同步由 `WalSyncer` **完全独立**处理，不参与写路径

**只读控制：**
```cpp
bool SqlExecutor::rejectWrite(QString& response) const {
    if (m_readOnly || !ReplState::instance().canWrite()) {
        response = "-ERR|403|Read-only slave node";
        return true;
    }
    return false;
}
```
从库模式下所有写命令返回 403。

### 8.4 管道命令执行（executeCommand）

管道协议的命令执行直接内联在 `SqlExecutor::executeCommand()` 中，不经过 `execute()` 路径。

| 命令 | 核心逻辑 |
|------|---------|
| `PCMD_CREATE` | 过滤用户 id 列 → prepend `id:STRING:256` → 建内存表 → `WAL_CREATE` |
| `PCMD_SET_PK` | `table->setPrimaryKey(pkColumn)` → `WAL_SET_PK` |
| `PCMD_CREATE_INDEX` | `table->createIndex(column)` → `WAL_CREATE_INDEX` |
| `PCMD_INSERT` | `buildRecordFromFields()` + 类型校验 → `insertRecord()` → `WAL_INSERT` |
| `PCMD_UPDATE_OR_INSERT` | 有 id 字段 → `findRecordById()` 更新；否则需 `upsertRecord()` |
| `PCMD_UPDATE` | `executeUpdateCommand()` — SET 字段 / WHERE 条件分离 |
| `PCMD_DELETE` | 优先 `fields["id"]`；否则按 WHERE 扫描删除 |
| `PCMD_DELETE_RANGE` | 索引范围扫描删除 |
| `PCMD_DELETE_IN` | 索引 IN 集合删除 |
| `PCMD_SELECT` | 按 WHERE 扫描 → `formatRecordsResponse()` |
| `PCMD_SELECT_ALL` | `getAllRecords()` → `formatRecordsResponse()` |
| `PCMD_SELECT_RANGE` | 索引范围扫描 |
| `PCMD_SELECT_IN` | 索引 IN 集合扫描 |
| `PCMD_DESC` | 返回 `getColumnTypes()` 每列的 `col`/`type`（**含 id 列**） |
| `PCMD_SHOW_TABLES` | 返回所有表名（伪行 `table=表名`） |
| `PCMD_LOAD_FROM_DB` | 从商用库按列加载数据覆盖内存表 |
| `PCMD_DROP` | 删内存表 → `WAL_DROP` |

### 8.5 商用库恢复

**`recoverFromCommercialDb(connector)`：**
- WAL 为空时在启动阶段 6 调用
- 遍历商用库所有表 → `loadTableFromDb()` 逐表加载
- 每行数据写入内存 + WAL

**`loadTableFromDb(connector, tableName, response, requireWalSynced)`：**
- `requireWalSynced=true` 时检查 `WalSyncer::isFullySynced()`，否则返回 409
- 获取列名 → 创建内存表 → `fetchAllRows()` 批量读取 → 逐行 insertRecord + WAL
- 列类型默认为 `STRING:256`

---

## 9. 网络层（Network）

### 9.1 TcpServer

封装 `QTcpServer`，管理多客户端连接。

```cpp
class TcpServer : public QObject {
    QTcpServer*                  m_server;
    QHash<int, TcpSocket*>       m_connections;  // socketId → TcpSocket*
    int                          m_nextId;

signals:
    void clientConnected(int socketId);
    void clientDisconnected(int socketId);
    void messageReceived(int socketId, const QString& message);
};
```

**关键流程：**
1. `listen()` → `QTcpServer::listen()`，新连接 `onNewConnection()` 分配 socketId
2. `TcpSocket` 内部处理 TCP 粘连包（`\n` 分隔协议行）
3. 收到完整消息 → 发射 `messageReceived(socketId, message)` 给 `SessionHandler`

### 9.2 SessionHandler（会话处理器）

会话处理器是 TCP 消息到 SQL 引擎的**桥梁**，核心功能是**双协议识别与路由**。

**协议识别逻辑：**

```cpp
bool SessionHandler::isSqlFormat(const QString& msg) const {
    QString upper = msg.trimmed().toUpper();
    // 标准 SQL 关键字开头 → SQL 格式
    return (upper.startsWith("INSERT ") || upper.startsWith("SELECT ") ||
            upper.startsWith("UPDATE ") || upper.startsWith("DELETE ") ||
            upper.startsWith("CREATE ") || upper.startsWith("DROP ")   ||
            upper.startsWith("SHOW "));
}
```

**消息处理流程（`onMessageReceived`）：**

```text
收到原始消息
  │
  ├─ 特殊命令：PING → 应答 PONG；QUIT → OK|bye + 关闭连接
  │
  ├─ ProtocolParser::isProtocol() 识别管道格式
  │   └→ handleProtoRequest() → ProtocolParser::parse() → executor->executeCommand()
  │
  ├─ isSqlFormat() 识别 SQL 格式
  │   └→ handleSqlRequest() → parser->parse() → executor->execute() → formatResult()
  │
  └─ 都不是 → ERROR|102|Invalid request format
```

**业务客户端日志：**
首次收到非 PING 的业务消息时记录 `客户端已连接`（LOG_INFO），PING 探测不记录。

### 9.3 协议格式判断细节

| 判断方法 | 逻辑 |
|---------|------|
| `isSqlFormat()` | 消息以 SQL 关键字（`INSERT `、`SELECT ` 等）**后跟空格**开头 |
| `ProtocolParser::isProtocol()` | 首字段（`|` 分隔的第一个）是已知命令名 |

注意：`SHOW TABLES` 作为 SQL 关键字匹配（`SHOW `），而管道命令 `SHOW_TABLES` 不带空格。`SELECT|users|name=Tom` 先被 `isProtocol()` 匹配为管道（`SELECT` 是已知命令），不会走 SQL 路径。

### 9.4 Protocol（旧版协议）

旧版 `|` 分隔协议，定义 9 种命令（`CMD_INSERT ~ CMD_QUIT`）。响应格式：
- `OK|message` — 成功
- `ERROR|code|message` — 失败

在新代码中主要作为辅助函数提供 `buildOkResponse()` / `buildErrorResponse()`。

### 9.5 ProtocolParser（管道协议解析器）

管道协议是 SimpleIMDB 的**主要外部接口协议**，GUI 客户端和程序化访问均使用该协议。

**命令枚举（17 种）：**

```cpp
enum ProtoCommand {
    PCMD_UNKNOWN           = 0,
    PCMD_CREATE            = 1,   // CREATE|table|col:type|...
    PCMD_SET_PK            = 2,   // SET_PK|table|col
    PCMD_CREATE_INDEX      = 3,   // CREATE_INDEX|table|col
    PCMD_INSERT            = 4,   // INSERT|table|col=val|...
    PCMD_UPDATE_OR_INSERT   = 5,   // UPDATE_OR_INSERT|table|id=xxx|...
    PCMD_DELETE            = 6,   // DELETE|table|col=val|...
    PCMD_DELETE_RANGE      = 7,   // DELETE_RANGE|table|col|from|to
    PCMD_SELECT            = 8,   // SELECT|table|col=val|...
    PCMD_SELECT_RANGE      = 9,   // SELECT_RANGE|table|col|from|to
    PCMD_SELECT_ALL        = 10,  // SELECT_ALL|table
    PCMD_DROP              = 11,  // DROP|table
    PCMD_SHOW_TABLES       = 12,  // SHOW_TABLES
    PCMD_LOAD_FROM_DB      = 13,  // LOAD_FROM_DB|table
    PCMD_SELECT_IN         = 14,  // SELECT_IN|table|col|v1|v2|...
    PCMD_DELETE_IN         = 15,  // DELETE_IN|table|col|v1|v2|...
    PCMD_DESC              = 16,  // DESC|table
    PCMD_UPDATE            = 17,  // UPDATE|table|SET|...|WHERE|...
};
```

**解析结构体：**

```cpp
struct ProtoRequest {
    ProtoCommand  command;         // 命令类型
    bool          hasError;        // 解析是否有错误
    QString       errorMsg;        // 错误消息
    QString       tableName;       // 表名
    QVariantMap   fields;          // col=val 字段（INSERT/DELETE/SELECT 条件）
    QStringList   createColumns;   // 建表列名
    QStringList   createTypes;     // 建表列类型
    QString       pkColumn;        // 主键列
    QString       indexColumn;     // 索引列
    QString       rangeColumn;     // 范围列（RANGE/IN 命令）
    QString       rangeFrom;       // 范围起点
    QString       rangeTo;         // 范围终点
    QStringList   inValues;        // IN 值列表
    QVariantMap   setFields;       // UPDATE 的 SET 字段
};
```

**解析过程：**
1. 按 `|` 分割消息
2. 第一部分识别命令名
3. 根据命令类型解析后续字段：
   - `CREATE` → 表名 + 列定义（支持 `col:TYPE` 格式）
   - `INSERT/UPDATE_OR_INSERT` → 表名 + `key=value` 字段（`parseField()` 要求 `=`）
   - `DELETE/SELECT` → 表名 + `key=value` 条件
   - `DELETE_RANGE/SELECT_RANGE` → 表名 + 列 + from + to
   - `SELECT_IN/DELETE_IN` → 表名 + 列 + 值列表
   - `UPDATE` → 表名 + SET 段（`key=value`）+ WHERE 段（`key=value`）

**响应格式：**

| 响应类型 | 格式 | 示例 |
|---------|------|------|
| 成功 | `+OK\|message` | `+OK\|Inserted 1 row` |
| 失败 | `-ERR\|code\|message` | `-ERR\|404\|Table not found: users` |
| 查询 | `+ROWS\|n\n\|k=v\|...\n\|k=v\|...\n+END` | 含多行数据 |

---

## 10. WAL 模块

### 10.1 WalEntry（WAL 条目）

WAL 中每条记录的结构：

```cpp
struct WalEntry {
    QDateTime   timestamp;   // 操作时间戳
    WalOperation operation;  // 操作类型
    QString     tableName;   // 表名
    QByteArray  data;        // 操作数据（Record 序列化）
    quint32     checksum;    // CRC32 校验和
};
```

**操作类型（`WalOperation`）：**

| 枚举值 | 值 | WAL 操作 | data 内容 |
|--------|----|---------|----------|
| WAL_INSERT | 1 | 插入记录 | `Record::toByteArray()`（QDataStream 序列化） |
| WAL_UPDATE | 2 | 更新记录 | `Record::toByteArray()` |
| WAL_DELETE | 3 | 删除记录 | `Record::toByteArray()`（保存删除前的记录） |
| WAL_CREATE | 4 | 创建表 | `name:TYPE,name:TYPE,...`（逗号分隔的列定义） |
| WAL_DROP | 5 | 删除表 | 空（`QByteArray()`） |
| WAL_SET_PK | 6 | 设置主键 | 主键列名 |
| WAL_CREATE_INDEX | 7 | 创建索引 | 索引列名 |

**二进制格式（写入文件）：**

```
| 字段        | 字节数 | 说明           |
|------------|--------|---------------|
| timestamp  | 8      | 时间戳（毫秒）  |
| operation  | 4      | 操作类型       |
| tableLength| 4      | 表名长度       |
| tableName  | N      | 表名 UTF-8     |
| dataLength | 4      | 数据长度       |
| data       | N      | 操作数据       |
| checksum   | 4      | CRC32 校验和   |
```

**CRC32 校验：**每条 WAL 条目在写入时计算校验和，读取时验证（防止磁盘损坏）。

### 10.2 WalManager（WAL 文件管理器）

管理 WAL 目录的文件生命周期：

| 方法 | 功能 |
|------|------|
| `createWalWriter()` | 创建新的 WAL 写入文件 |
| `rotateWalFile()` | 文件轮转（当前文件超过 `MaxFileSize` 时） |
| `readAllWalFiles()` | 按顺序读取所有 WAL 文件 |
| `getCurrentWalFile()` | 获取当前写入的文件路径 |
| `getWalDir()` | 获取 WAL 目录 |

- WAL 文件命名：`wal_YYYYMMDD_HHmmss_序号.log`
- 多历史文件支持：轮转后旧文件保留，新记录写入新文件

### 10.3 WalWriter（WAL 异步写入线程）

`WalWriter` 是 `QThread` 子类，提供异步批量写入能力。

**内部机制：**

```cpp
class WalWriter : public QThread {
    QQueue<WalEntry> m_pendingEntries;   // 待写入队列
    QMutex           m_queueMutex;       // 队列互斥锁
    QWaitCondition   m_queueCond;        // 队列条件变量
    int              m_flushIntervalMs;  // 刷盘间隔（默认 1000ms）
    WalManager*      m_walManager;
    qint64           m_seqCounter;       // 序列号计数器

signals:
    void entryCommitted(const WalEntry& entry, qint64 seq);  // 落盘后发射
};
```

**线程主循环（`run()`）：**
1. 等待 `m_flushIntervalMs` 或被 `enqueueEntry()` 唤醒
2. 批量读取 `m_pendingEntries` 队列中的所有条目
3. 为每个条目计算 CRC32 校验和
4. 一次性写入 WAL 文件 + `flush()` 刷盘
5. 发射 `entryCommitted(entry, seq)` — 主库用于推送复制

**`m_replayingWal` 标志：**当从 WAL 重放数据时（`applyWalEntry`），跳过 `writeWalEntry()` 以避免重复写入。

**`entryCommitted` 信号与主从复制的关系：**
- 主库模式下：`WalWriter::entryCommitted` → `MasterReplicator::onWalEntryCommitted` → 编码为 `REPL` 帧 → 推送到所有从库

### 10.4 WalReader（WAL 读取器）

```cpp
class WalReader : public QObject {
    WalManager* m_walManager;

public:
    QList<WalEntry> readAll();          // 读取所有 WAL 条目
    QList<WalEntry> readSince(int seq); // 从指定 seq 开始读取
};
```

### 10.5 WalSyncer（WAL→商用库 同步线程）

`WalSyncer` 是 `QThread` 子类，负责将 WAL 中的操作异步同步到商用库。

**Checkpoint 断点续传：**

同步进度通过 `data/wal/.checkpoint` 文件持久化（只存一个整数：`m_syncedCount`）。

```cpp
class WalSyncer : public QThread {
    WalManager*    m_walManager;
    DbConnector*   m_connector;
    WalReader*     m_reader;
    QString        m_checkpointFile;     // "data/wal/.checkpoint"
    int            m_syncedCount;        // 已同步的条目数
    int            m_checkIntervalMs;    // 检查间隔（默认 1000ms）
    bool           m_stopped;
};

// 静态方法（线程安全）
static bool readCheckpointFile(const QString& path, int& outCount);
static bool writeCheckpointFile(const QString& path, int count);
```

**线程主循环（`run()`）：**
1. 加载 checkpoint：`loadCheckpoint()`
2. 循环（`while(!m_stopped)`）：
   - `msleep(m_checkIntervalMs)` — 等待检查间隔
   - `m_reader->readAll()` — 读取所有 WAL 条目
   - 若 `totalEntries > m_syncedCount`，开始同步新条目
   - 检查商用库连接：`m_connector->ensureConnection()`
   - `beginTransaction()` → 逐条执行对应 SQL → `commitTransaction()`
   - 成功后 `m_syncedCount += synced` + `saveCheckpoint()`
   - 发射 `checkpointUpdated(m_syncedCount)` — 主库广播给从库
3. 若某条同步失败 → `rollbackTransaction()` → 下次循环重试

**同步映射（WAL 操作 → 商用库 SQL）：**

| WAL 操作 | 商用库操作 |
|---------|-----------|
| `WAL_CREATE` | `CREATE TABLE`（解析列定义 → VARCHAR2/NUMBER/INT 类型） |
| `WAL_DROP` | `DROP TABLE`（幂等：表不存在当成功） |
| `WAL_INSERT/UPDATE` | MERGE（Oracle/达梦）或 REPLACE（MySQL）按列写入 |
| `WAL_DELETE` | `DELETE FROM table WHERE id=?` |
| `WAL_SET_PK` | `ALTER TABLE DROP PRIMARY KEY` + `ADD PRIMARY KEY` |
| `WAL_CREATE_INDEX` | `CREATE INDEX idx_table_col ON table (col)` |

**幂等设计：**
- 建表失败 → 检查是否 "already exists" → 是则视为成功
- 删表失败 → 检查是否 "does not exist" → 是则视为成功
- 任何同步失败 → 回滚事务 → 下次重试（checkpoint 不推进）

**类型映射（商用于库建表）：**

| IMDB 类型 | Oracle/达梦 | MySQL |
|-----------|------------|-------|
| STRING:N | VARCHAR2(N) | VARCHAR(N) |
| INT | NUMBER | INT |
| FLOAT | NUMBER | DOUBLE |
| TIMESTAMP | TIMESTAMP | TIMESTAMP |

Oracle/达梦建表时列名带双引号（`"col"`）以处理保留字。

### 10.6 宕机一致性（Crash Consistency）

**恢复流程（`SqlExecutor::recoverFromWal`）：**

```
1. readAll() 读取所有 WAL 条目
2. 第一轮：处理 WAL_CREATE → 创建 MemoryTable + 恢复列定义
3. 第二轮：按顺序重放数据操作
   - 校验 CRC32 → 失败则跳过
   - WAL_INSERT → 构建 Record → insertRecord（id 已存在则跳过，幂等）
   - WAL_UPDATE → 构建 Record → updateRecord
   - WAL_DELETE → 解析 id → deleteRecordById
   - WAL_SET_PK → setPrimaryKey
   - WAL_CREATE_INDEX → createIndex
4. 第三轮：处理 WAL_DROP → 删除已创建的表
```

**设计保障：**
- **先内存后 WAL** — 每个写操作先成功写入内存表，再异步写 WAL
- **WAL 顺序性** — 条目按写入时间顺序排列，重放保持严格顺序
- **CRC32 校验** — 每条 WAL 条目都有校验和，防止磁盘损坏的数据被错误重放
- **幂等重放** — INSERT 时若 ID 已存在则跳过（适用于崩溃后部分写入的场景）
- **商用库独立** — 商用库同步完全异步，不参与内存库的宕机恢复路径

---

## 11. 持久化模块（Persistence）

### 11.1 DbConnector（商用库连接）

封装 `QSqlDatabase`，支持三种商用库，提供线程安全的连接管理。

```cpp
class DbConnector : public QObject {
    QString   m_connectionName;   // "simpleimdb"
    QSqlDatabase m_database;      // QSqlDatabase 实例
    RdbmsType m_dbType;           // RDBMS_ORACLE / RDBMS_DM / RDBMS_MYSQL
    QString   m_host, m_port, m_user, m_password, m_dbName, m_dbPath;
    bool      m_connParamsSaved;  // open() 后保存参数，支持重连
    mutable QMutex m_mutex;       // 线程安全
};
```

**支持三种数据库：**

| 数据库 | RDBMS 环境变量 | Qt 驱动 | 默认端口 |
|--------|---------------|---------|---------|
| Oracle | 未设置 | QOCI | 1521 |
| 达梦 DM | `dmbase` | QDM | 5236 |
| MySQL | `jcbase` | QMYSQL | 3306 |

**关键功能：**

| 方法 | 功能 |
|------|------|
| `open()` | 建立连接；保存连接参数供后续重连 |
| `close()` | 关闭连接 |
| `ensureConnection()` | 探测（PING SQL）+ 断线自动重连 |
| `executeQuery()` | 执行 SELECT |
| `executeNonQuery()` | 执行 INSERT/UPDATE/DELETE/DDL |
| `executeUpsert()` | 按 id 幂等写入（MERGE/REPLACE） |
| `executeUpsertFields()` | 按列值幂等写入（跨线程安全，内部创建 QSqlQuery） |
| `executeDeleteById()` | 按 id 删除 |
| `listTables()` | 列出所有用户表 |
| `getColumnNames()` | 获取表的列名列表 |
| `fetchAllRows()` | 获取表的所有行数据 |
| `tableExists()` | 检查表是否存在 |
| `createTable()` / `dropTable()` | DDL 操作 |

**断线重连机制：**
- `ensureConnection()` 先用简单的 PING SQL 探测
- 若失败 → `forceReconnectUnlocked()` 关闭旧连接并用保存的参数重建
- 所有需要连接的公共方法内部先调用 `ensureConnection()`

### 11.2 其他持久化组件

- `AsyncWriter`：异步写入的抽象封装
- `HealthChecker`：定期健康探测线程
- `WriteOperation`：写操作的数据结构封装

---

## 12. 主从复制模块（Replication）

### 12.1 架构概览

| 角色 | 业务 :3306 | 复制 :3307 | WalSyncer | 可写 |
|------|-----------|-----------|-----------|------|
| **standalone** | 读写 | 无 | 启动 | 是 |
| **master** | 读写 | 监听（推 WAL） | 启动 | 是 |
| **slave** | **只读** | 连主（收 WAL） | **不启动** | 否 |

### 12.2 ReplState（复制运行时状态）

全局单例，持久化到 `data/wal/replication/repl.meta`。

```cpp
class ReplState {
    ReplicationRole m_role;          // 当前角色：STANDALONE/MASTER/SLAVE
    qint64          m_epoch;         // 任期号（晋升时递增）
    qint64          m_nextSeq;       // 下一条 WAL 序列号
    qint64          m_lastAppliedSeq;// 从库最后应用的序列号
    qint64          m_lastKnownMasterSeq; // 已知的主库最大序列号
    bool            m_readOnly;      // 是否只读
    QString         m_nodeId;        // 节点标识
};
```

`canWrite()` 返回 `role() == MASTER || role() == STANDALONE` 且 `!m_readOnly`。

### 12.3 ReplProtocol（复制线协议）

`REPL` 帧用于推送数据，`CTRL` 帧用于控制交互。

```text
# 数据帧
REPL|seq|epoch|op|table|data_base64|checksum

# 控制帧
CTRL|HELLO|node_id|last_seq|epoch           # 从库握手
CTRL|ACK|seq                                 # 从库应答
CTRL|READY|master_seq|epoch|wal_synced        # 主库追平完成
CTRL|CHECKPOINT|epoch|wal_synced_count        # 商用库 checkpoint 广播

# 心跳
PING / PONG
```

### 12.4 MasterReplicator（主库复制器）

- 监听 TCP `:3307`（`ReplicaPort`），接受从库连接
- 每个 WAL 条目落盘后通过 `entryCommitted` 信号推送到所有从库
- `WalSyncer` 每批同步成功后通过 `checkpointUpdated` 信号广播 `CHECKPOINT`

**从库握手（`handleHello`）：**
1. 解析 HELLO 中的 `slaveLastSeq` 和 `slaveEpoch`
2. 从 `slaveLastSeq+1` 起补发 WAL 历史（`readAllWalFiles()`）
3. 发送 `READY` 帧（含主库 `m_syncedCount` 和当前 epoch）
4. 若从库 epoch 高于主库，仍以主库 epoch 推送（从库在 READY 后对齐）

**UDP 发现应答（`MasterDiscoveryResponder`）：**
- 监听 `DiscoveryPort`（默认 3308）
- 收到 `IMDB|FIND_MASTER|<nodeId>` → 单播 `IMDB|MASTER|<本机IPv4>|<ReplicaPort>|<MasterPort>|<epoch>|<nodeId>`

### 12.5 SlaveReplicator（从库复制器）

- 连接主库 `:3307` → 发送 `HELLO` → 接收增量 WAL
- 自动重连定时器（默认 5 秒间隔）

**消息处理流程（`processLines`）：**
1. 逐行解析协议帧
2. `PING` → 应答 `PONG` + 心跳计数
3. `REPL` 帧 → `handleReplMessage()`：
   - 检查 epoch（忽略过期 epoch）
   - 检查 seq（去重：跳过 `<= lastAppliedSeq`）
   - `ReplProtocol::buildWalEntryFromRepl()` 重建 `WalEntry`
   - `executor->applyWalEntry(entry, writeLocalWal=true)` 应用到内存 + 本地 WAL
   - 更新 `lastAppliedSeq` + 发送 `ACK`
4. `CTRL|READY` → 更新 epoch/lastKnownMasterSeq + 设置 `m_snapshotReady` + 同步 checkpoint
5. `CTRL|CHECKPOINT` → `applyWalCheckpoint()` 写入本地 `.checkpoint`

**checkpoint 同步逻辑（`applyWalCheckpoint`）：**
- 从库写入的 checkpoint 不超过本地 WAL 条数（防止晋升后 WalSyncer 越界）
- 若主库推送的 checkpoint 大于本地 WAL 条数，降到本地 WAL 条数

### 12.6 FailoverManager（故障检测与自动晋升）

**检测周期（`onCheckTimeout`）：**
1. 确认当前角色为 SLAVE
2. `probeMasterBusinessPort()` — TCP 连接主库 3306，发送 `PING`，等待 `PONG`
3. 检查 `SlaveReplicator::isConnected()` — 复制通道状态
4. 两者均 OK → 重置失败计数
5. 业务探测失败 → 递增失败计数
6. **仅复制断而业务通** → 不递增计数，不晋升（日志：`复制通道断开但主库业务端口仍可达`）

**晋升条件（全部满足）：**
- `EnableAutoFailover=true`
- `failureCount >= FailureDetectionCount`（默认 3）
- `lastKnownMasterSeq - lastAppliedSeq <= MaxReplicationLag`（默认 1000）
- 距上次晋升 ≥ `FailoverCooldownMs`（默认 15000ms）

**探测方式（`probeMasterBusinessPort`）：**
- 创建独立 `QTcpSocket` 连接主库业务端口
- 发送 `PING\n` → 等待最多 `timeoutMs` 获取 `PONG` 响应
- 连接失败或无 `PONG` 均视为业务不可达

### 12.7 RoleManager（角色切换）

`promoteToMaster(replicaPort)` 执行步骤：

1. `ReplState::incrementEpoch()` → 新 epoch
2. `ReplState::setRole(REPL_ROLE_MASTER)` + `setReadOnly(false)`
3. 停止 `SlaveReplicator` 并销毁
4. 创建 `MasterReplicator` → `start(replicaPort)` 监听 :3307
5. 连接 `WalWriter::entryCommitted` → `MasterReplicator::onWalEntryCommitted`
6. `SessionHandler::setReadOnly(false)` — 解除业务端只读
7. `WalSyncer::start()` — 启动商用库同步
8. 发射 `roleChanged("master")`

### 12.8 MasterDiscovery（UDP 主库发现）

**从库启动时：**
- `MasterDiscovery::findMaster()` 向全网广播 `IMDB|FIND_MASTER|<nodeId>`
- 共 `DiscoveryAttempts` 次（默认 5），间隔 `DiscoveryIntervalMs`（默认 1000ms）
- **全部无应答 → 自动升主**：`epoch+1`，直接以 master 模式运行，不再连接复制端口

**主库应答：**
- `MasterDiscoveryResponder` 监听 UDP `DiscoveryPort`（默认 3308）
- 收到广播 → 单播 `IMDB|MASTER|<IPv4>|<ReplicaPort>|<BusinessPort>|<epoch>|<nodeId>`
- 自动选择本机 IPv4 地址（过滤 127.0.0.1）

**Standalone 模式：** 不启动任何 UDP 发现组件。

---

## 13. 管道协议详解

### 13.1 请求格式汇总

```text
# DDL（数据定义）
CREATE|表名|col:TYPE[:len]|col:TYPE[:len]|...
SET_PK|表名|主键列名
CREATE_INDEX|表名|列名
DESC|表名
SHOW_TABLES
DROP|表名

# DML（数据操作）
INSERT|表名|col=val|col2=val2|...
UPDATE_OR_INSERT|表名|id=内部id|col=val|...
UPDATE|表名|SET|col=val|WHERE|cond=v
DELETE|表名|id=内部id
DELETE|表名|col=val
DELETE_RANGE|表名|列|from值|to值
DELETE_IN|表名|列|v1|v2|v3|...

# 查询
SELECT|表名|col=val|...
SELECT_ALL|表名
SELECT_RANGE|表名|列|from值|to值
SELECT_IN|表名|列|v1|v2|v3|...

# 特殊
LOAD_FROM_DB|表名
```

### 13.2 字段格式要求

**必须 `key=value` 格式**。`ProtocolParser::parseField()` 要求包含 `=`。

错误示例（会被拒绝）：
```text
INSERT|users|name,age|Tom,25          # ❌ 无 =，fields 为空
SELECT|users||                        # ❌ 无条件，fields 为空
```

正确示例：
```text
INSERT|users|name=Tom|age=25          # ✅
SELECT|users|name=Tom                 # ✅
```

### 13.3 响应格式

```text
# 成功
+OK|message
+OK|Inserted 1 row
+OK|Table created: users (2 columns)

# 失败
-ERR|404|Table not found: users
-ERR|403|Read-only slave node
-ERR|400|字段类型校验失败: ...

# 查询结果
+ROWS|2
|id=17798532660859463|name=Tom|age=25
|id=17798532660859464|name=Jerry|age=30
+END
```

### 13.4 SQL 协议（兼容模式）

```sql
CREATE TABLE t (c1, c2);
INSERT INTO t (c1, c2) VALUES (v1, v2);
SELECT * FROM t WHERE c1=v1;
UPDATE t SET c1=v1 WHERE c2=v2;
DELETE FROM t WHERE c1=v1;
DROP TABLE t;
SHOW TABLES;
```

响应格式：`OK|message`（成功）、`ERROR|code|message`（失败）、`OK|行数|k1=v1,k2=v2;k1=v1,k2=v2`（查询）。

---

## 14. GUI 客户端

### 14.1 整体架构

GUI 客户端由两部分组成：`ImdbClient`（网络通信层）和 `MainWindow`（用户界面层）。

```
用户操作
  │
  ▼
MainWindow（主窗口 UI）
  │  onConnect / onRefreshTables / onInsert / onUpdate / onDelete ...
  │
  ▼
ImdbClient（TCP 客户端）
  │  sendCommand("CREATE|table|col:type|...")
  │  sendAndRead() → parseResponse()
  │
  ▼ TCP :3306
SimpleIMDB 服务端
```

### 14.2 ImdbClient（网络通信层）

`ImdbClient` 封装 `QTcpSocket`，专门处理**管道协议**。

```cpp
class ImdbClient : public QObject {
    QTcpSocket* m_socket;

    // 核心方法
    bool connectToHost(host, port);
    ImdbResponse sendCommand(cmd);       // 发送管道命令→解析响应
    QStringList listTables();            // SHOW_TABLES
    ImdbResponse selectAll(tableName);   // SELECT_ALL
    ImdbResponse loadFromDb(tableName);  // LOAD_FROM_DB
};
```

**TCP 分包处理（`sendAndRead`）：**
```cpp
QString ImdbClient::sendAndRead(const QString& line) {
    m_socket->write(line.toUtf8() + "\n");
    // 循环读取直到响应完整（最多 10 次 retry，每次 500ms 超时）
    QString response;
    for (int retry = 0; retry < 10; ++retry) {
        m_socket->waitForReadyRead(500);
        response += QString::fromUtf8(m_socket->readAll());
        if (response.contains("+END")) break;          // 查询响应完整
        if (response.startsWith("+OK")) break;          // 操作成功
        if (response.startsWith("-ERR")) break;         // 错误响应
    }
    return response.trimmed();
}
```

**响应解析（`parseResponse`）：**
- `-ERR|...` → `resp.ok = false`
- `+OK|...` → `resp.ok = true`
- `+ROWS|count\n|k=v|...\n+END` → 解析每行的 `key=value` 字段到 `resp.rows`

```cpp
struct ImdbResponse {
    bool ok;
    QString message;
    int rowCount;
    QList<QVariantMap> rows;  // 每行一个 QVariantMap
};
```

### 14.3 MainWindow（主窗口）

**UI 布局（四大面板）：**

```
┌─────────────────────────────────────────────────────────┐
│  [连接面板] 主机: [127.0.0.1] 端口: [3306] [连接] 状态 │
├──────────┬──────────────────────────────────────────────┤
│ 表列表   │ 表数据                                       │
│ ┌──────┐ │ [刷新数据] [商用库反刷] [插入行] [提交修改]   │
│ │users │ │ [删除选中行]                                 │
│ │orders│ │ ┌──────┬──────┬──────┐                      │
│ └──────┘ │ │ name │ age  │ city │                      │
│ [刷新]   │ ├──────┼──────┼──────┤                      │
│ [建表]   │ │ Tom  │ 25   │ BJ   │                      │
│ [删表]   │ │ Jerr │ 30   │ SH   │                      │
│          │ └──────┴──────┴──────┘                      │
├──────────┴──────────────────────────────────────────────┤
│  [命令面板] 手动命令: [________________] [执行]          │
├─────────────────────────────────────────────────────────┤
│  [日志面板]                                              │
└─────────────────────────────────────────────────────────┘
```

**关键操作与协议映射：**

| GUI 操作 | 发送命令 | 说明 |
|---------|---------|------|
| 连接 | TCP `connectToHost` | 3 秒超时 |
| 刷新表列表 | `SHOW_TABLES` | 解析 `table=` 字段 |
| 加载数据 | `SELECT_ALL\|表名` | 空表时额外调用 `DESC\|表名` 获取列头 |
| 建表 | `CREATE\|表名\|col:TYPE\|...` | 通过 `CreateTableDialog` 收集列定义 |
| 删表 | `DROP\|表名` | 二次确认对话框 |
| 新行提交 | `INSERT\|表名\|col=val\|...` | **无 id= 字段** |
| 已有行修改 | `UPDATE_OR_INSERT\|表名\|id=内部id\|col=val\|...` | 含 `id=` 内部 ID |
| 删除行 | `DELETE\|表名\|id=内部id` | 按内部 ID 删除 |
| 商用库反刷 | `LOAD_FROM_DB\|表名` | 要求 WAL 已全部同步 |

**id 隐藏机制：**
- `isIdColumn(col)`：大小写不敏感判断 `col == "id"`
- `loadTableData()`：表头不含 id 列；通过 `setRowInternalId()` 将 id 存入 `RowIdRole`
- `onUpdate()`：有 `getRowInternalId()` → `UPDATE_OR_INSERT`；无 → `INSERT`
- `CreateTableDialog::getColumns()`：自动跳过 `id` 列

**空表处理：**
- `SELECT_ALL` 返回空行时，调用 `DESC|表名` 获取列定义
- 服务端 `DESC` 返回**含 id 列**的全部列类型 → 客户端过滤 `isIdColumn` 后再设表头

**脏行追踪：**
- `m_dirtyRows`（`QSet<int>`）：记录已修改的行索引
- `onCellChanged()`：加载期间（`m_loading=true`）不标脏
- `onUpdate()`：逐行提交，成功的清除脏标记，失败的保留让用户重试

### 14.4 CreateTableDialog（建表对话框）

独立模态对话框，收集表名和字段定义。

| UI 控件 | 说明 |
|---------|------|
| 表名输入框 | `QLineEdit` |
| 字段表格（3 列） | 列名 / 类型（下拉：STRING/INT/FLOAT/TIMESTAMP）/ 长度（spin 1-4000） |
| 添加字段 / 删除字段 | 增删行 |
| 创建表 / 取消 | 确认/取消 |

**输出格式：**
`getColumns()` 返回 `QStringList`，每项格式：
- `STRING` 且有长度：`"col:STRING:256"`
- 非 STRING：`"col:INT"`
- 无类型：`"col"`

### 14.5 encode_converter.py（编码转换工具）

独立 Python 脚本，用于在 GBK 和 UTF-8 之间转换源文件编码。

```bash
# 转换为 UTF-8
python encode_converter.py . --encoding utf-8 --ext .cpp,.h

# 转换为 GBK（备份）
python encode_converter.py . --encoding gbk --ext .cpp,.h --backup

# 从 .bak 还原
python encode_converter.py . --restore
```

- 使用 `chardet` 自动检测源编码
- 敏感编码（cp1250/cp1251/cp1252/ISO-8859-1/ISO-8859-2/ascii）统一当作 GBK
- 跳过自身文件

---

## 15. 命令行参数与运行时行为

### 15.1 参数列表

| 参数 | 作用 | 覆盖配置项 |
|------|------|-----------|
| `--master` | 以主库模式启动 | `Mode=master` |
| `--slave` | 以从库模式启动 | `Mode=slave`，自动 `EnableAutoFailover=true` |
| `--node-id <id>` | 设置节点 ID | `NodeId` |
| `--port <N>` | 设置业务端口 | `Port` |
| `-c <path.ini>` | 加载额外配置文件 | `mergeFromFile` 覆盖合并 |

### 15.2 模式行为差异

| 行为 | standalone | master | slave |
|------|-----------|--------|-------|
| WalSyncer | 启动 | 启动 | **不启动** |
| MasterReplicator | 不启动 | 启动 :3307 | 不启动 |
| SlaveReplicator | 不启动 | 不启动 | 启动，连接主库 |
| FailoverManager | 不启动 | 不启动 | 启动（若启用） |
| MasterDiscoveryResponder | 不启动 | 启动 :3308 | 不启动 |
| UDP 寻主广播 | 不发 | 不发 | 启动时广播 `DiscoveryAttempts` 次 |
| setReadOnly | false | false | true（业务端只读） |

---

## 16. 配置说明

文件：`IMDB/config/default.ini`，`QSettings` INI 格式。

### 16.1 [Server]

| 键 | 默认值 | 说明 |
|----|--------|------|
| Port | 3306 | 业务端口 |
| MaxConnections | 100 | 最大连接数 |
| Timeout | 30000 | 连接超时（ms） |

### 16.2 [Log]

| 键 | 默认值 | 说明 |
|----|--------|------|
| Level | INFO | DEBUG/INFO/WARN/ERROR/FATAL |
| File | logs/simpleimdb.log | 相对 IMDB 目录 |
| MaxFileSize | 10485760 | 日志文件轮转大小（10MB） |

### 16.3 [WAL]

| 键 | 默认值 | 说明 |
|----|--------|------|
| Dir | ./data/wal | WAL 文件目录 |
| EnableWAL | true | 是否启用 WAL |
| MaxFileSize | 52428800 | WAL 文件轮转大小（50MB） |
| FlushInterval | 1000 | WalWriter 刷盘间隔（ms） |
| SyncInterval | 1000 | WalSyncer 同步间隔（ms） |

### 16.4 [Database]

| 键 | 默认值 | 说明 |
|----|--------|------|
| Host | MASTER_HOST | 商用库主机 |
| Port | 5236 | 商用库端口 |
| User | YOUR_DB_USER | 用户名 |
| Password | YOUR_DB_PASSWORD | 密码 |
| DbName | YOUR_DB_NAME | 数据库名/SID |

商用库驱动由**环境变量 `RDBMS`** 选择（非 ini 配置）：

| RDBMS | 数据库 | Qt 驱动 |
|-------|--------|---------|
| 未设置 | Oracle | QOCI |
| `dmbase` | 达梦 DM | QDM |
| `jcbase` | MySQL | QMYSQL |

### 16.5 [Storage]

| 键 | 默认值 | 说明 |
|----|--------|------|
| MaxMemorySize | 104857600 | 内存表最大大小（100MB） |
| EnablePersistence | true | 是否启用持久化 |

### 16.6 [Replication]

| 键 | 默认值 | 说明 |
|----|--------|------|
| Mode | standalone | master/slave/standalone |
| NodeId | node1 | 本节点 ID |
| MasterPort | 3306 | 主库业务端口（从库探测用） |
| ReplicaPort | 3307 | 复制专用端口 |
| DiscoveryPort | 3308 | UDP 主库发现端口 |
| DiscoveryAttempts | 5 | 从库广播寻主次数 |
| DiscoveryIntervalMs | 1000 | 每次广播等待（ms） |

### 16.7 [Failover]

| 键 | 默认值 | 说明 |
|----|--------|------|
| EnableAutoFailover | true | 从库自动晋升 |
| CheckInterval | 2000 | 检测周期（ms） |
| HeartbeatTimeout | 5000 | 探测超时（ms） |
| FailureDetectionCount | 3 | 连续失败次数触发晋升 |
| FailoverCooldownMs | 15000 | 晋升冷却（ms） |
| MaxReplicationLag | 1000 | 最大允许复制滞后（seq） |

### 16.8 [Performance]

| 键 | 默认值 | 说明 |
|----|--------|------|
| EnableQueryCache | true | 查询缓存 |
| MaxCacheSize | 1000 | 缓存最大条目数 |
| SlowQueryThreshold | 1000 | 慢查询阈值（ms） |

---

## 17. 编译与运行

### 17.1 服务端

```bash
cd IMDB
qmake simpleimdb.pro
make           # 或 gmake
export RDBMS=dmbase  # 可选：选择商用库类型
./simpleimdb
```

**单机模式：**
```bash
./simpleimdb                              # standalone 模式
./simpleimdb --master --node-id host128   # 主库模式
./simpleimdb --slave --node-id host130    # 从库模式
```

### 17.2 GUI

```bash
cd gui
qmake SimpleIMDB_GUI.pro
make
./simpleimdb_gui
```

连接 `127.0.0.1:3306` 即可操作。

### 17.3 编译脚本注意事项

| 脚本 | 行为 |
|------|------|
| `IMDB/build.sh` | 编译后 `gmake clean`，并 `rm -rf logs data` → **测试 WAL 恢复时勿用** |
| `gui/build.sh` | 编译后 `gmake clean`，**不**删除 data |

---

## 18. 已知限制与设计约束

| 类别 | 限制 | 说明 |
|------|------|------|
| **SQL 功能** | 无 JOIN、聚合、子查询 | 仅支持单表 CRUD |
| **管道协议** | 字段必须 `key=value` | 不支持 `col1,col2|v1,v2` 旧格式 |
| **主从脑裂** | 无第三方仲裁 | 依赖 epoch + 冷却时间，非强一致 |
| **从库晋升** | 需主库业务口 + 复制口均不可达 | 仅复制断而业务通不会晋升 |
| **客户端切换** | 无虚拟 IP | 故障后需人工改连当前主库 IP |
| **复制滞后** | `MaxReplicationLag` 限制 | 滞后过大时从库拒绝晋升 |
| **商用库类型** | 固定三种 | Oracle/达梦/MySQL，不支持其他 |
| **DESC 服务端** | 返回含 id 列 | 仅 GUI 过滤显示 |
| **C++98 限制** | 无 lambda/auto/move 语义 | 代码风格受限于 Qt4 + C++98 |
| **编码** | GBK | 源码与服务端运行时均为 GBK |
| **连接 ID** | `int` 类型 | 非 `qintptr`，受限于 Qt4 API |
| **DM 驱动** | `tableExists` 不可靠 | 建表依赖幂等处理 |

---

*文档结束*
