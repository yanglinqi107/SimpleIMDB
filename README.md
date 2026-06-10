# SimpleIMDB

基于 **Qt 4.7 + C++98** 的内存数据库服务，配套 **GUI 桌面客户端** 与 **Python 测试工具**。

## 项目结构

```
SimpleIMDB/
├── IMDB/                    # 服务端源码与 simpleimdb 可执行文件
│   ├── config/ common/ network/ persistence/ replication/ sql/ storage/
│   ├── wal/                  # WAL 相关实现
│   └── data/wal/             # 运行时 WAL 文件目录
├── gui/                     # simpleimdb_gui（mainwindow + imdbclient）
├── tests/                   # 测试脚本与 SQL 批处理文件
├── SimpleIMDB设计文档.md
└── SimpleIMDB测试指南.md
```

完整目录树见设计文档第 2 章。

## 运行前准备

- 安装 Qt 4.7 开发环境，确保 `qmake` 命令可用。
- 安装 GNU Make 或系统等效的构建工具。
- 编辑 `IMDB/config/default.ini`：
  - 在 `[Database]` 部分填写实际商用数据库主机、端口、用户名、密码、数据库名/SID。
  - 如果仅做本机测试，可将 `Host=127.0.0.1` 并根据 `RDBMS` 选择合适的数据库类型。
- 确认 `IMDB/data/wal/` 目录存在且可写，必要时手动创建。
- 如果启用主从复制，检查 `MasterPort`、`ReplicaPort`、`DiscoveryPort` 是否与网络策略一致，并设置 `--master` / `--slave`、`--node-id` 参数。
- 运行前建议先检查 `IMDB/config/default.ini` 中无示例敏感值。

### 关键配置项说明

`IMDB/config/default.ini` 是服务端启动时读取的主配置文件，常见需要关注的 Sections 和字段：

- `[Server]`
  - `Port`：业务监听端口，默认 `3306`。
  - `Timeout`：TCP 连接超时（毫秒）。
- `[Database]`
  - `Host`：商用数据库地址。
  - `Port`：商用数据库端口（Oracle 默认 `1521`，DM 默认 `5236`，MySQL 默认 `3306`）。
  - `User`：数据库用户名。
  - `Password`：数据库密码。
  - `DbName`：数据库名 / SID / 服务名。
- `[WAL]`
  - `Dir`：WAL 文件保存目录。
  - `EnableWAL`：是否启用 WAL 持久化。
- `[Replication]`
  - `Mode`：`standalone` / `master` / `slave`。
  - `NodeId`：节点 ID，`--node-id` 命令行参数优先。
  - `MasterPort`：主库业务端口。
  - `ReplicaPort`：复制通道端口。
  - `DiscoveryPort`：UDP 寻主端口。
- `[Failover]`
  - `EnableAutoFailover`：从库自动晋升开关。

> 启动前请确保 `IMDB/config/default.ini` 中的数据库连接信息与实际环境匹配，测试环境请使用占位符或本地地址，不要将真实凭证保存在仓库中。

## 快速开始

### 1. 编译并启动服务端

```bash
cd IMDB
qmake simpleimdb.pro && make
./simpleimdb
```

默认监听 **3306** 端口，配置文件为 `IMDB/config/default.ini`。

商用库类型由环境变量 `RDBMS` 决定：
- `dmbase` → 达梦
- `jcbase` → MySQL
- 未设置 → Oracle

### 2. 启动 GUI 客户端（可选）

```bash
cd gui
qmake SimpleIMDB_GUI.pro && make
./simpleimdb_gui
```

连接 `127.0.0.1:3306` 后可在界面中管理表、编辑数据。界面**不显示**内核自动生成的 `id` 列。

### 3. 运行测试

```bash
cd tests
python test_client.py
python test_client.py --batch test_basic.sql
python test_client.py --port 3306 --host 127.0.0.1
python test_persistence.py
```

`tests/test_client.py` 支持交互模式、批量 SQL 文件执行，以及基于端口/主机的连接配置。

## 协议说明

服务端在同一 TCP 端口上支持多种命令格式：

- **管道协议**（推荐）
- **简化 SQL**

响应格式为 `+OK|...` / `-ERR|...` / `+ROWS|...`。

管道协议命令示例：

```
CREATE|users|name:STRING:256|age:INT
INSERT|users|name=zhangsan|age=25
SELECT_ALL|users
UPDATE_OR_INSERT|users|id=xxx|name=zhangsan|age=26
DELETE|users|id=xxx
```

`test_client.py` 也可以发送常规 SQL 语句，例如：

```sql
INSERT INTO users (name, age) VALUES ('Tom', 25);
SELECT * FROM users;
```

完整命令列表与协议说明见 [SimpleIMDB测试指南.md](SimpleIMDB测试指南.md)。

## 主从复制（可选）

```bash
# 主库（业务口 3306，复制口 3307 在 default.ini 中配置）
./simpleimdb --master --node-id host128

# 从库（UDP 广播寻主，默认 5 次失败后自动升主）
./simpleimdb --slave --node-id host130
```

- **3306**：业务端口，主库读写，从库只读。
- **3307**：复制通道（`ReplicaPort`），WAL 以复制帧同步。
- **3308**：从库广播主库发现端口。

主库宕机后，从库内的 **FailoverManager** 可自动晋升。具体启动顺序与故障切换请参见 [SimpleIMDB测试指南.md](SimpleIMDB测试指南.md) 第 9 章。

## 文档索引

| 文档 | 内容 |
|------|------|
| [SimpleIMDB设计文档.md](SimpleIMDB设计文档.md) | 架构、主从复制、故障切换、双协议 |
| [SimpleIMDB测试指南.md](SimpleIMDB测试指南.md) | 测试用例、批量执行、主从与自动故障切换 |

## 核心设计原则

- **内存库是主**：写操作先更新内存，再写 WAL
- **WAL 是持久化真相源**：宕机后从 WAL 重放恢复
- **商用库是异步备份**：`WalSyncer` 从 WAL 同步到 Oracle/达梦/MySQL
- **id 列由内核自动生成**：建表时无需手工指定 `id` 列
