#!/usr/bin/env python
# -*- coding: utf-8 -*-
"""
SimpleIMDB 持久化 + WAL 恢复测试
=================================
验证数据在程序重启后通过 WAL 恢复机制保留。

测试流程:
1. 插入测试数据
2. 等待 WAL 刷盘（确保 WAL 文件写入）
3. 提示用户 kill 进程
4. 重新启动服务器
5. 查询数据，验证 WAL 恢复成功

用法:
    # 终端1: 启动服务器
    cd IMDB && ./simpleimdb

    # 终端2: 运行测试
    python test_persistence.py [--port 3306]
"""

import sys
import socket
import time


class SimpleIMDBClient:
    def __init__(self, host='127.0.0.1', port=3306, timeout=5):
        self.host = host
        self.port = port
        self.timeout = timeout
        self.sock = None

    def connect(self):
        try:
            self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            self.sock.settimeout(self.timeout)
            self.sock.connect((self.host, self.port))
            return True, "connected"
        except Exception as e:
            return False, str(e)

    def disconnect(self):
        if self.sock:
            try:
                self.sock.close()
            except:
                pass
            self.sock = None

    def send_command(self, command):
        if not self.sock:
            return False, "not connected"
        try:
            data = (command.rstrip('\n') + '\n').encode('utf-8')
            self.sock.sendall(data)
            response = b''
            while True:
                chunk = self.sock.recv(4096)
                if not chunk:
                    break
                response += chunk
                if b'\n' in response:
                    break
            return True, response.decode('utf-8').strip()
        except Exception as e:
            return False, str(e)


def wait_for_server(host, port, max_retries=10, interval=1):
    """等待服务器启动"""
    for i in range(max_retries):
        try:
            sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            sock.settimeout(1)
            sock.connect((host, port))
            sock.close()
            return True
        except:
            time.sleep(interval)
    return False


def extract_row_count(resp):
    """从 OK|N|... 响应中提取行数"""
    parts = resp.split('|')
    if len(parts) >= 2:
        try:
            return int(parts[1])
        except ValueError:
            pass
    return -1


def extract_rows(resp):
    """从 OK|N|row1;row2;... 响应中提取行列表"""
    parts = resp.split('|')
    if len(parts) >= 3 and parts[2]:
        return [r for r in parts[2].split(';') if r]
    return []


def test_persistence(port=3306):
    """执行 WAL 持久化测试"""
    host = '127.0.0.1'
    print("=" * 60)
    print("  SimpleIMDB WAL 持久化测试")
    print("=" * 60)

    # 步骤 1: 连接服务器
    print("\n[步骤1] 连接服务器...")
    client = SimpleIMDBClient(host, port)
    ok, resp = client.connect()
    if not ok:
        print("  [失败] 无法连接: %s" % resp)
        print("  请先启动 SimpleIMDB: cd IMDB && ./simpleimdb")
        return False
    print("  [OK] 已连接")

    # 先测试 PING
    ok, resp = client.send_command("PING")
    if ok and resp.strip() == "PONG":
        print("  [OK] PING -> PONG")
    else:
        print("  [警告] PING 响应异常: %s" % resp)

    # 步骤 2: 创建表 + 插入数据
    print("\n[步骤2] 创建测试表并插入数据...")
    test_data = [
        (1, "Alice",   28, "Beijing"),
        (2, "Bob",     35, "Shanghai"),
        (3, "Charlie", 22, "Guangzhou"),
    ]

    ok, resp = client.send_command("CREATE TABLE wal_test (id, name, age, city)")
    if ok and resp.startswith("OK"):
        print("  [OK] CREATE TABLE wal_test")
    else:
        print("  [跳过] 建表: %s (表可能已存在，继续)" % resp)

    insert_count = 0
    for row in test_data:
        sql = "INSERT INTO wal_test (id, name, age, city) VALUES (%d, %s, %d, %s)" % row
        ok, resp = client.send_command(sql)
        if ok and resp.startswith("OK"):
            insert_count += 1
            print("  [OK] 插入 id=%d" % row[0])
        else:
            print("  [失败] 插入 id=%d: %s" % (row[0], resp))

    # 步骤 3: 查询确认（重启前）
    print("\n[步骤3] 查询确认数据（重启前）...")
    ok, resp = client.send_command("SELECT * FROM wal_test")
    row_count = extract_row_count(resp)
    rows = extract_rows(resp)

    print("  响应: %s" % resp)
    print("  行数: %d" % row_count)
    for row in rows:
        print("    %s" % row)

    if row_count != insert_count:
        print("  [警告] 行数 %d != 插入数 %d" % (row_count, insert_count))

    # 步骤 4: 等待 WAL 刷盘
    print("\n[步骤4] 等待 WAL 刷盘（2秒）...")
    client.disconnect()
    time.sleep(2)
    print("  [OK] WAL 应该已刷盘")

    # 步骤 5: 提示用户重启
    print("\n" + "=" * 60)
    print("  请执行以下操作:")
    print("  1. 停止 SimpleIMDB 服务器 (Ctrl+C 或 kill)")
    print("  2. 确认文件系统有 WAL 文件:")
    print("     ls -la ./wal/")
    print("     应该看到 .checkpoint 和 .log 文件")
    print("  3. 重新启动 SimpleIMDB 服务器:")
    print("     cd IMDB && ./simpleimdb")
    print("  4. 按回车键继续验证...")
    print("=" * 60)
    try:
        input()
    except EOFError:
        pass

    # 步骤 6: 重新连接
    print("\n[步骤5] 重新连接服务器...")
    client = SimpleIMDBClient(host, port)
    ok, resp = client.connect()
    if not ok:
        print("  [失败] 无法连接: %s" % resp)
        print("  服务器可能未启动，请检查后重试")
        return False
    print("  [OK] 已连接")

    # 步骤 7: 验证数据
    print("\n[步骤6] 验证 WAL 恢复数据...")
    ok, resp = client.send_command("SELECT * FROM wal_test")
    row_count = extract_row_count(resp)
    rows = extract_rows(resp)

    print("  响应: %s" % resp)
    print("  行数: %d (期望: %d)" % (row_count, insert_count))

    for row in rows:
        print("    %s" % row)

    # 判定结果
    print("\n" + "=" * 60)
    if row_count == insert_count:
        print("  [PASS] WAL 持久化测试通过!")
        print("  数据在 kill 后重启仍然完整保留 (%d 条记录)" % row_count)
        print("=" * 60)

        # 额外验证: 再插入一条，确认重启后仍可写入
        print("\n[附加] 验证重启后写入能力...")
        ok, resp = client.send_command(
            "INSERT INTO wal_test (id, name, age, city) VALUES (4, Dave, 40, Chengdu)"
        )
        if ok and resp.startswith("OK"):
            print("  [OK] 新增记录成功")
            ok, resp = client.send_command("SELECT * FROM wal_test")
            new_count = extract_row_count(resp)
            print("  当前总行数: %d (期望: 4)" % new_count)
            if new_count == 4:
                print("  [PASS] 重启后写入能力正常")
            else:
                print("  [警告] 行数不符合预期")
        else:
            print("  [失败] 重启后写入异常: %s" % resp)

        client.disconnect()
        return True
    elif row_count == 0:
        print("  [FAIL] WAL 恢复测试失败!")
        print("  重启后数据全部丢失 (0 条记录)")
        print("  排查步骤:")
        print("  1. 检查 ./wal/ 目录下是否有 .log 文件:")
        print("     ls -la ./wal/")
        print("  2. 检查服务器启动日志，搜索 'WAL恢复':")
        print("     grep -i 'wal' simpleimdb.log")
        print("  3. 确认配置文件 config/default.ini 中:")
        print("     [WAL]")
        print("     EnableWAL=true")
        print("     Dir=./wal")
        print("=" * 60)
        client.disconnect()
        return False
    else:
        print("  [PARTIAL] 数据部分恢复: %d/%d 条" % (row_count, insert_count))
        print("  可能存在 WAL 条目丢失，请检查:")
        print("  1. 是否在 WAL 刷盘前就 kill 了进程")
        print("  2. 检查服务器日志中 'WAL恢复' 相关信息")
        print("=" * 60)
        client.disconnect()
        return False


def main():
    port = 3306
    for i, arg in enumerate(sys.argv):
        if arg == '--port' and i + 1 < len(sys.argv):
            port = int(sys.argv[i + 1])

    ok = test_persistence(port)
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
