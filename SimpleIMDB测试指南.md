# SimpleIMDB 测试指南

> **版本**：v1.4.0  
> **日期**：2026-06-03  
> **依据**：当前 `IMDB/`、`gui/`、`tests/` 源码（对照全部 .h/.cpp 逐一校验）

---

## 目录

1. [测试组件](#1-测试组件)
2. [环境准备](#2-环境准备)
3. [协议说明（必读）](#3-协议说明必读)
4. [测试一：SQL（test_client.py）](#4-测试一sqltest_clientpy)
5. [测试二：管道协议](#5-测试二管道协议)
6. [测试三：GUI（simpleimdb_gui）](#6-测试三guisimpleimdb_gui)
7. [测试四：商用库同步](#7-测试四商用库同步)
8. [测试五：WAL 重启恢复](#8-测试五wal-重启恢复)
9. [测试六：主从复制与故障切换](#9-测试六主从复制与故障切换)
10. [批量脚本说明](#10-批量脚本说明)
11. [常见问题](#11-常见问题)
12. [检查表](#12-检查表)

---

## 1. 测试组件

| 路径 | 文件 | 协议 | 说明 |
|------|------|------|------|
| `IMDB/` | `simpleimdb` | 双协议 | 被测服务端，默认端口 3306 |
| `gui/` | `simpleimdb_gui` | **仅管道** | `ImdbClient` 只解析 `+OK`/`-ERR`/`+ROWS` |
| `tests/` | `test_client.py` | SQL 为主 | `parse_response` 识别 `OK`/`ERROR`/`PONG` |
| `tests/` | `test_basic.sql` | SQL + 第 10 组旧管道 | 见 [9. 批量脚本说明](#9-批量脚本说明) |
| `tests/` | `test_persistence.py` | SQL | 需人工重启服务端 |

---

## 2. 环境准备

### 2.1 编译服务端

```bash
cd IMDB
qmake simpleimdb.pro
make
```

达梦环境：

```bash
export RDBMS=dmbase
./simpleimdb
```

工作目录在启动时会设为 `IMDB/`，WAL 写入 `./data/wal/`，日志写入 `logs/simpleimdb.log`。

### 2.2 启动成功日志

应包含（允许商用库连接 ERROR 但进程继续）：

```text
WalWriter 已桥接到 SqlExecutor
WAL同步器线程已启动（商用库异步同步中）
===== SimpleIMDB 启动完成 =====
```

### 2.3 编译 GUI

```bash
cd gui
qmake SimpleIMDB_GUI.pro
make
./simpleimdb_gui
```

### 2.4 注意 build.sh

| 脚本 | 行为 |
|------|------|
| `IMDB/build.sh` | 编译后 **gmake clean**，并 **rm -rf logs data** |
| `gui/build.sh` | 编译后 clean，**不**删除 data |

测试 WAL 恢复时不要刚跑完 `IMDB/build.sh`，否则 `data/wal` 会被删掉。

---

## 3. 协议说明（必读）

同一端口 **3306**，两套协议，**响应格式不同**。

### 3.1 管道协议（GUI、推荐手动验证）

**规则：** 字段必须是 `key=value`。`ProtocolParser::parseField` 无 `=` 的段会被忽略。

| 类型 | 格式 |
|------|------|
| 成功 | `+OK\|message` |
| 失败 | `-ERR\|code\|message` |
| 查询 | `+ROWS\|n` + `\|k=v\|...` 行 + `+END` |

示例：

```text
SELECT_ALL|users
→ +ROWS|1
  |id=17798532660859463|name=Tom|age=25
  +END
```

`CREATE` 成功示例（列数不含 id）：

```text
CREATE|users|name:STRING:256|age:INT
→ +OK|Table created: users (2 columns)
```

### 3.2 SQL 协议（test_client.py 默认）

| 类型 | 格式 |
|------|------|
| 成功 | `OK\|message` |
| 失败 | `ERROR\|code\|message` |
| 查询 | `OK\|行数\|k1=v1,k2=v2;...` |
| 心跳 | `PONG` |

### 3.3 test_client 与管道响应

`test_client.py` 的 `parse_response()` **不解析** `+OK`/`-ERR`/`+ROWS`（只处理 `OK`/`ERROR`/`PONG`）。对管道命令可能显示 `UNKNOWN` 或判为失败，但终端仍会打印**原始响应文本**（含多行数据，`\n` 会渲染为换行）。

需要注意的是 `send_command()` 读到第一个 `\n` 即停止接收；管道查询响应（`+ROWS|n\n...\n+END\n`）在 TCP 数据包较大或分片时可被截断。本机 127.0.0.1 小数据量通常不受影响。验证管道协议建议：

- 使用 **GUI**，或
- 使用 **telnet / nc** 直连 3306 查看完整响应，
- 或在 `test_client` 交互中直接看 raw 文本。

---

## 4. 测试一：SQL（test_client.py）

### 4.1 运行

```bash
# 终端 1
cd IMDB && ./simpleimdb

# 终端 2
cd tests
python test_client.py
python test_client.py --port 3306
python test_client.py --host 127.0.0.1 --timeout 10
```

### 4.2 用例

```sql
CREATE TABLE users (name, age)
INSERT INTO users (name, age) VALUES (zhangsan, 25)
INSERT INTO users (name, age) VALUES (lisi, 30)
SELECT * FROM users
UPDATE users SET age=26 WHERE name=zhangsan
SELECT * FROM users
DELETE FROM users WHERE name=lisi
SELECT * FROM users
DROP TABLE users
SHOW TABLES
```

### 4.3 通过标准

| 步骤 | 预期 |
|------|------|
| CREATE | `OK` 且含 Table created |
| INSERT | Inserted 1 row |
| SELECT | 行数正确，值无多余引号 |
| UPDATE | Updated 1 rows |
| DELETE | Deleted 1 rows |

---

## 5. 测试二：管道协议

在 `test_client.py` 交互模式中输入（查看原始响应），或仅用 GUI。

### 5.1 基本 CRUD

```text
CREATE|demo|name:STRING:256|age:INT
INSERT|demo|name=Alice|age=20
SELECT_ALL|demo
```

从 `SELECT_ALL` 响应记下 `id=...`，再执行：

```text
UPDATE_OR_INSERT|demo|id=<上一步的id>|name=Alice|age=21
SELECT_ALL|demo
DELETE|demo|id=<id>
DROP|demo
```

预期：插入 `+OK|Inserted 1 row`；更新 `+OK|Updated 1 row`；删除 `+OK|Deleted 1 row`。

### 5.2 业务主键 Upsert

```text
CREATE|orders|order_id:STRING:64|amount:INT
SET_PK|orders|order_id
UPDATE_OR_INSERT|orders|order_id=O001|amount=100
UPDATE_OR_INSERT|orders|order_id=O001|amount=200
SELECT_ALL|orders
```

第二次应为 `+OK|Updated 1 row`。

### 5.3 条件 UPDATE

```text
CREATE|t|name:STRING:64|status:INT
INSERT|t|name=a|status=1
INSERT|t|name=b|status=2
UPDATE|t|SET|status=9|WHERE|name=a
SELECT|t|name=a
```

### 5.4 错误格式（应失败）

以下**不符合当前解析器**，应得到 `-ERR` 或字段为空错误：

```text
INSERT|users|name,age|Tom,25          # 无 =，fields 为空
SELECT|users||                        # 无条件，fields 为空
```

这与 `tests/test_basic.sql` 第 10 组相同，见下文。

---

## 6. 测试三：GUI（simpleimdb_gui）

### 6.1 流程

1. 启动 `simpleimdb` 与 `simpleimdb_gui`。
2. 连接 `127.0.0.1:3306`。
3. **建表**：表名 `gui_test`，字段 `name`/STRING/256、`age`/INT。  
   - 日志：`CREATE|gui_test|name:STRING:256|age:INT`  
   - 表头**只有 name、age**（无 id）。
4. **插入**：插入行 → 填数据 →「提交修改」。  
   - 日志：`INSERT|gui_test|name=...|age=...`（**无 id=**）。
5. **修改**：改已有行 →「提交修改」。  
   - 日志：`UPDATE_OR_INSERT|gui_test|id=xxx|...`  
   - 行数不变。
6. **删除**：选中行 →「删除选中行」。  
   - 日志：`DELETE|gui_test|id=xxx`（不是 `DELETE_IN|表|id|值`）。
7. **空表切换**：建空表 `empty_a`，有数据的 `empty_b`，来回切换；`empty_a` 列名应对应自身定义，不沿用 `empty_b`。

### 6.2 GUI 与代码对应关系

| 行为 | 代码位置 |
|------|---------|
| 过滤 id 列 | `loadTableData`、`CreateTableDialog::getColumns` |
| 行 id 存储 | `RowIdRole`、`setRowInternalId` / `getRowInternalId` |
| 脏行提交 | `onUpdate` + `m_dirtyRows` |
| 读响应 | `imdbclient.cpp` `sendAndRead` / `parseResponse` |

### 6.3 通过标准

| 项 | 标准 |
|----|------|
| 建表后列 | 无 id 列 |
| 新行 | INSERT，无 id |
| 改行 | UPDATE_OR_INSERT，含 id= |
| 删行 | DELETE，含 id= |
| 空表 | DESC 后列名正确 |

---

## 7. 测试四：商用库同步

前提：`[Storage] EnablePersistence=true`，商用库连接成功，`RDBMS` 正确。

### 7.1 落库格式（与代码一致）

| 层级 | 数据形态 |
|------|----------|
| **内存表 / WAL** | `Record::toByteArray()`，WAL 条目中为**序列化二进制** |
| **商用库表** | **按列存储**，与内存表列对应：`id` + 用户列（如 `name`、`age`），**没有**整行塞进单个 `data` BLOB 列 |

`WalSyncer::syncRecord` 会从 WAL 反序列化 `Record`，再调用 `DbConnector::executeUpsertFields` 做 MERGE（Oracle/达梦）或 REPLACE（MySQL）。  
`createTableInDb` 按 WAL 中 `CREATE` 的列定义建表（`name:STRING:256|age:INT` → 对应 SQL 类型）。

### 7.2 验证步骤

1. 用管道或 SQL 建表并插入（示例表名 `users`）：

```text
CREATE|users|name:STRING:64|age:INT
INSERT|users|name=Tom|age=25
```

2. 等待 2–5 秒，日志应含：`WalSyncer: 商用库创建表成功`、`WalSyncer: 成功同步`。

3. 在商用库中查询（达梦 / Oracle 表名、列名多为创建时带双引号的大小写，按实际表名调整）：

```sql
-- 查表是否存在（数据字典里表名常为大写）
SELECT table_name FROM user_tables WHERE UPPER(table_name) = UPPER('users');

-- 查业务列（不是查 BLOB data）
SELECT "id", "name", "age" FROM "users";
```

MySQL 示例：

```sql
SELECT id, name, age FROM users;
```

4. 核对：**行数**、**各列明文值**（`name`、`age`）与内存库 `SELECT_ALL|users` 一致即可。

### 7.3 从商用库恢复（可选）

WAL 为空启动时，`recoverFromCommercialDb` / `LOAD_FROM_DB` 通过 `fetchAllRows` 按列读回，再写入内存与 WAL。验证恢复后内存数据与商用库列值一致。

**`LOAD_FROM_DB` 限制：** 仅当 **WAL 已全部同步至商用库**（`WalSyncer` 待同步条数为 0）时允许执行；存在未同步条目则返回 `-ERR|409|WAL not fully synced...`。GUI 在数据工具栏提供 **「商用库反刷」** 按钮（需先选中表）。

---

## 8. 测试五：WAL 重启恢复

```sql
CREATE TABLE wal_test (k, v)
INSERT INTO wal_test (k, v) VALUES (k1, v1)
INSERT INTO wal_test (k, v) VALUES (k2, v2)
SELECT * FROM wal_test
```

停服（Ctrl+C）→ 再 `./simpleimdb` → 再 `SELECT * FROM wal_test`，应仍为 2 行。

日志应含：`开始从WAL恢复内存数据`、`WAL恢复完成`。

或使用 `python test_persistence.py`（按提示人工 kill/重启）。

**注意：** `test_persistence.py` 脚本内部的排查提示写的是 `ls -la ./wal/`，但默认 WAL 目录是 `./data/wal/`（参见 `config/default.ini` 中 `[WAL] Dir=./data/wal`）。如排查 WAL 文件请确认实际路径。

---

## 9. 测试六：双机主从部署与故障切换（128 / 130）

本章以实际部署 IP 为例：

| 机器 | IP | 角色（初次） |
|------|-----|--------------|
| 主机 A | **MASTER_HOST** | 主库 |
| 主机 B | **SLAVE_HOST** | 从库（128 故障后自动升主） |

目标：**128 故障 → 130 升主**；**130 故障（128 已作备库）→ 128 再升主**。故障切换在**从库/备库进程内**完成，无需单独哨兵程序。

### 9.1 拓扑与端口

```
  GUI / test_client
        │
        │ TCP 3306（业务：读写或只读）
        ▼
  ┌─────────────┐     TCP 3307（复制 REPL 流）     ┌─────────────┐
  │ 192.168.    │ ◄────────────────────────────── │ 192.168.    │
  │ 126.128     │                                 │ 126.130     │
  │ 当前主库     │                                 │ 当前从库     │
  └─────────────┘                                 └─────────────┘
```

| 端口 | 说明 |
|------|------|
| **3306** | 业务端口（`[Server] Port`），两台机器可同为 3306（IP 不同） |
| **3307** | 复制端口（`[Replication] ReplicaPort`），**当前主库**监听，备库连接对端 3307 |

两台机器的 `IMDB/data/wal/` **各自独立**，不要共享目录或 NFS。

### 9.2 配置文件与命令行（`IMDB/config/default.ini`）

#### 加载顺序

```text
1. 启动时始终加载 config/default.ini（Database、WAL、Log、ReplicaPort=3307 等全量项）
2. 命令行 --master / --slave / --node-id / --port 覆盖 default.ini 中对应键（未指定则用 ini）
3. 可选 -c extra.ini 再合并覆盖（一般双机不需要）
```

双机**只维护一份** `default.ini`（两台可相同，至少改好 `[Database]`、`[WAL] Dir`）。主从差异靠启动参数。

| 命令行 | 作用 |
|--------|------|
| `--master` | `Mode=master`，关闭自动晋升；主库监听 UDP 3308 应答寻主广播 |
| `--slave` | `Mode=slave`，开启自动晋升；启动时 UDP 广播寻主（`DiscoveryAttempts` 次，默认 5） |
| `--node-id <id>` | 本节点 ID，建议 `host128` / `host130` |

从库**无需**配置主库 IP：向 `DiscoveryPort`（默认 **3308**）发 `IMDB|FIND_MASTER|<nodeId>`，主库单播应答 `IMDB|MASTER|<ip>|<replica>|<biz>|<epoch>|<nodeId>`。  
连续 `DiscoveryAttempts` 次无应答则**自动升主**（与运行中 FailoverManager 晋升独立，用于冷启动无主场景）。

`MasterPort`、`ReplicaPort`、`DiscoveryPort` 等沿用 `default.ini`（业务 3306、复制 3307、发现 3308）。

商用库：两台 `[Storage] EnablePersistence` 可按需开启；从库在**晋升前**不启动 `WalSyncer`，晋升为主后才写商用库。

### 9.3 编译与环境（两台各执行一次）

```bash
cd /path/to/SimpleIMDB/IMDB
qmake simpleimdb.pro
make          # 或 gmake

# 商用库类型（按现场）
export RDBMS=dmbase    # 或 jcbase / 不设为 Oracle
```

**防火墙**（两台互相放行，示例）：

```bash
# 允许对端访问本机 3306、3307（TCP）及 3308（UDP 主库发现）
iptables -A INPUT -s MASTER_HOST -p tcp --dport 3306 -j ACCEPT
iptables -A INPUT -s MASTER_HOST -p tcp --dport 3307 -j ACCEPT
iptables -A INPUT -s MASTER_HOST -p udp --dport 3308 -j ACCEPT
iptables -A INPUT -s SLAVE_HOST -p tcp --dport 3306 -j ACCEPT
iptables -A INPUT -s SLAVE_HOST -p tcp --dport 3307 -j ACCEPT
iptables -A INPUT -s SLAVE_HOST -p udp --dport 3308 -j ACCEPT
```

### 9.4 初次启动（128 主 + 130 从）

**顺序：必须先启 128，再启 130。**

**在 MASTER_HOST 上：**

```bash
cd IMDB
mkdir -p data/wal/replication logs
./simpleimdb --master --node-id host128
```

成功日志关键字：

```text
运行模式: master
主节点复制服务启动成功，监听端口: 3307
WAL同步器线程已启动（商用库异步同步中）
```

**在 SLAVE_HOST 上：**

```bash
cd IMDB
mkdir -p data/wal/replication logs
./simpleimdb --slave --node-id host130
```

成功日志关键字：

```text
运行模式: slave
连接到主节点复制端口: MASTER_HOST:3307
从库模式: 业务端口只读
从库复制快照/追平完成 (READY)    # 追平后出现
```

若 130 先启动、128 未就绪，130 会后台重连，128 起来后应自动连上。

### 9.5 功能测试（复制 + 从库只读）

使用 **telnet / nc / test_client.py / GUI** 向 **3306** 发管道命令（末尾换行 `\n`）。

**步骤 1：连主库 128 写入**

```bash
# 在任意能访问 128 的机器上（示例用 nc）
nc MASTER_HOST 3306
```

发送：

```text
CREATE|repl_t|name:STRING:64|score:INT
INSERT|repl_t|name=alice|score=100
SELECT_ALL|repl_t
```

预期：`+OK`、`*ROWS*` 含 `name=alice|score=100`。

**步骤 2：连从库 130 只读查询**

```bash
nc SLAVE_HOST 3306
```

```text
SELECT_ALL|repl_t
```

预期：与 128 相同一行。

**步骤 3：从库写应拒绝**

在 130 上：

```text
INSERT|repl_t|name=bob|score=50
```

预期：`-ERR|403|Read-only slave node`。

**步骤 4：主库再写，从库再查**

在 128 上：

```text
INSERT|repl_t|name=carol|score=200
```

等待 2～3 秒（WAL 刷盘 + 复制），在 130 上 `SELECT_ALL|repl_t`，应为 **2 行**。

**步骤 5：GUI（可选）**

| 阶段 | GUI 连接地址 | 说明 |
|------|--------------|------|
| 正常 | `MASTER_HOST:3306` | 读写 |
| 仅查从库 | `SLAVE_HOST:3306` | 只读，可验证数据已同步 |

**Python 客户端示例：**

```bash
cd tests
python test_client.py --host MASTER_HOST --port 3306
# 管道命令需在交互里手动输入，或自行用 socket 发送
```

### 9.6 故障切换测试 A：128 宕机 → 130 自动升主

| 步骤 | 操作 | 预期 |
|------|------|------|
| 1 | 保持 130 的 `simpleimdb` 运行 | — |
| 2 | 在 128 上 **Ctrl+C** 停掉 `simpleimdb` | — |
| 3 | 等待约 **6～10 秒**（默认 2s×3 次失败） | — |
| 4 | 查看 **130** 日志 | `满足自动故障切换条件`、`RoleManager: 晋升完成` |
| 5 | `nc SLAVE_HOST 3306`，执行 `INSERT\|repl_t\|...` | **写入成功**（已升主） |
| 6 | 查看 130 上 `data/wal/replication/repl.meta` | `epoch` 比升主前 +1 |

**客户端切换：** 之后 GUI / 业务统一连 **SLAVE_HOST:3306**。

**128 修复后启动（重要）：**

```bash
# 在 128 上 — 勿再用 --master（130 已是主）
./simpleimdb --slave --node-id host128
```

- 128 广播发现主库 130 后从 130 追数据，**只读**待命。
- 若 130 再宕，128 将自动升主（见 9.7）。

### 9.7 故障切换测试 B：130 宕机 → 128 自动升主

**前提：** 128 已用 `--slave --node-id host128` 运行且已发现 130 为主（9.6 之后），130 为当前主。

| 步骤 | 操作 | 预期 |
|------|------|------|
| 1 | 保持 128（standby）运行 | — |
| 2 | 在 130 上停掉 `simpleimdb` | — |
| 3 | 等待约 6～10 秒 | — |
| 4 | 查看 **128** 日志 | 晋升完成 |
| 5 | `nc MASTER_HOST 3306` 写入 | 成功 |
| 6 | GUI 改连 **MASTER_HOST:3306** | — |

**130 修复后启动：**

```bash
# 在 130 上 — 勿再用初次从库命令（128 已是主）
./simpleimdb --slave --node-id host130
```

此后 128 为主、130 为备；若 128 再宕，130 会再次自动升主（循环）。

### 9.8 角色与配置对照（循环记忆）

```text
  初次
    128 → --master --node-id host128
    130 → --slave --node-id host130

  128 宕机，130 升主
    业务连 130:3306
    128 修复 → --slave --node-id host128（广播发现 130）

  130 宕机，128 升主
    业务连 128:3306
    130 修复 → --slave --node-id host130（广播发现 128）
```

**禁止：** 130 已是主时，128 仍用 `--master` 启动（双主风险）。

### 9.9 启动命令速查

| 机器 | 场景 | 命令 |
|------|------|------|
| 128 | 初始主 | `./simpleimdb --master --node-id host128` |
| 130 | 初始从 | `./simpleimdb --slave --node-id host130` |
| 128 | 130 当主时的备 | `./simpleimdb --slave --node-id host128` |
| 130 | 128 当主时的备 | `./simpleimdb --slave --node-id host130` |

### 9.10 注意事项

1. **无虚拟 IP**：程序不会自动把客户端切到新主，故障后需人工改连 **当前主** 的 IP。
2. **探测逻辑**：仅复制口断、3306 仍通时，备库**不晋升**（日志：`复制通道断开但主库业务端口仍可达`）。
3. **复制滞后**：`MaxReplicationLag` 过大时不晋升，避免用旧数据当主。
4. **商用库 checkpoint**：主库 `WalSyncer` 的 `.checkpoint` 经复制线 `READY`/`CHECKPOINT` 同步到从库；升主后应日志显示 `加载checkpoint = N` 且无需对商用库重放全部 WAL。从库日志可见 `从库 WAL checkpoint 已同步`。
5. **单机重复测试**：同一台机开两个实例时，业务端口必须错开（如 3306 / 3308）；双机部署时两台均可使用 3306。

### 9.11 本机双实例快速验证（可选）

无两台物理机时，可在本机用 `127.0.0.1` 模拟，从库业务端口改为 `3308`（修改 ini 中 `[Server] Port`），复制仍连 `127.0.0.1:3307`。步骤与 9.4～9.7 相同，仅 IP 改为 `127.0.0.1`。

---

## 10. 批量脚本说明

### 10.1 test_basic.sql

```bash
python test_client.py --batch test_basic.sql
```

| 组 | 内容 | 预期 |
|----|------|------|
| 1–9 | SQL CRUD | 应全部 `OK` |
| 10 | 管道旧格式（旧版 H3 协议，无 key=value） | **当前代码下预期失败** |

第 10 组实际内容为：

```text
INSERT|users|id,name,age,city|6,Dave,40,Chengdu
SELECT|users||
```

原因：当前 `protocolparser.cpp` 的 `parseField()` 要求 `key=value` 格式（`indexOf('=')`），上述命令无 `=` 段，所有字段被跳过导致 `fields` 为空 → 报「表名或字段/条件为空」。另外 `test_client.py` 的 `send_command()` 读到第一个 `\n` 即停止，对管道多行响应可能截断，也会导致结果显示异常。

**建议：** 回归时以 1–9 组为准；第 10 组改为：

```text
INSERT|users|id=6|name=Dave|age=40|city=Chengdu
SELECT_ALL|users
```

或删除第 10 组。

### 10.2 test_persistence.py

```bash
python test_persistence.py
python test_persistence.py --port 3306
```

半自动：脚本暂停后需用户 kill 并重启 `simpleimdb`，再按回车继续。退出码 0 为通过。

---

## 11. 常见问题

### 管道命令在 test_client 里显示失败

正常。用 GUI 测试管道，或看原始响应是否 `+OK`。`test_client.py` 的 `HELP` 命令显示的管道格式（`col1,col2|val1,val2`）是旧版无 `key=value` 语法，当前代码已不支持，以附录速查表为准。

### GUI 修改后行数增加

日志必须是 `UPDATE_OR_INSERT|表|id=xxx|...`。若只有 `INSERT|表|...` 且无 id，会插入新行。

### GUI 删除无效

必须是 `DELETE|表|id=xxx`。`DELETE_IN|表|id|值` 不是当前支持的格式。

### 建表响应列数与界面列数

`+OK|Table created: t (2 columns)` 的 2 指**用户列**，不含自动追加的 id；与 GUI 表头一致。

### SELECT_ALL 有 id 但 GUI 无 id 列

服务端 `formatRecordsResponse` 总会输出 `id=`；GUI 在展示时过滤，在 `RowIdRole` 中保留。

### DESC 与 GUI 空表

服务端 `DESC` 的 `getColumnTypes()` **包含 id 列**；GUI `loadTableData` 空表分支会 `isIdColumn` 过滤后再设表头。

### IMDB/build.sh 后 WAL 没了

脚本会 `rm -rf data`，勿在需要持久化测试后执行。

### 商用库 Object already exists

`DbConnector` / `WalSyncer` 已对建表失败做幂等；若仍报错查 DM 驱动与日志。

### 双机复制连不上

- 确认 **先启主（128）再启从（130）**。
- `telnet MASTER_HOST 3307` 从 130 上应通。
- 从库须能收到主库 UDP 3308 应答（防火墙放行）；主库须已启动且为 `--master`。
- 若现场仅一台主库，**先启主再启从**，避免从库 5 次广播无果后误升主。

### 故障切换未触发

- 确认备库用 `--slave` 启动（会自动 `EnableAutoFailover=true`）。
- 必须主库 **3306 业务探测失败**（停进程），不能只断 3307。
- 等待时间 ≥ `CheckInterval × FailureDetectionCount`（默认约 6s）。

### 恢复节点后无法写入

- 修复回来的机器若当前不是主，应以 `--slave --node-id ...` 启动（自动广播发现当前主），业务口**只读**；写操作请到当前主 IP。

---

## 12. 检查表

| # | 项 | 工具 / 环境 | 结果 |
|---|-----|-------------|:----:|
| 1 | 服务启动 | 日志 | ☐ |
| 2 | SQL CRUD | test_client | ☐ |
| 3 | 管道 CRUD（key=value） | GUI 或 raw | ☐ |
| 4 | GUI 无 id 列 | GUI | ☐ |
| 5 | GUI 增删改 | GUI | ☐ |
| 6 | 空表切换 | GUI | ☐ |
| 7 | test_basic 1–9 组 | --batch | ☐ |
| 8 | 商用库同步 | disql | ☐ |
| 9 | WAL 重启 | 手动 / persistence | ☐ |
| 10 | **128 主 / 130 从 启动** | --master / --slave | ☐ |
| 11 | **130 从库 SELECT 与 128 一致** | nc 130:3306 | ☐ |
| 12 | **130 从库 INSERT 403** | nc 130:3306 | ☐ |
| 13 | **停 128 → 130 晋升** | 130 日志 + 130 可写 | ☐ |
| 14 | **128 standby 启动追平** | --slave --node-id host128 | ☐ |
| 15 | **停 130 → 128 晋升** | 128 日志 + 128 可写 | ☐ |
| 16 | **130 standby 启动** | --slave --node-id host130 | ☐ |

---

## 附录：管道命令速查（与 protocolparser.h 一致）

```text
CREATE|表|列:TYPE[:len]|...
SET_PK|表|主键列
CREATE_INDEX|表|列
INSERT|表|f1=v1|f2=v2
UPDATE_OR_INSERT|表|id=内部id|f1=v1|...
UPDATE|表|SET|f1=v1|WHERE|f2=v2
DELETE|表|id=内部id
DELETE|表|f1=v1
DELETE_RANGE|表|列|from|to
DELETE_IN|表|列|v1|v2|...
SELECT|表|f1=v1
SELECT_RANGE|表|列|from|to
SELECT_IN|表|列|v1|v2|...
SELECT_ALL|表
DESC|表
DROP|表
SHOW_TABLES
LOAD_FROM_DB|表
```

---

*文档结束*
