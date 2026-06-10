#!/usr/bin/env python
# -*- coding: utf-8 -*-
"""
SimpleIMDB 测试客户端
=====================
通过 TCP 连接 SimpleIMDB 服务器，发送 SQL 命令并接收响应。

用法:
    python test_client.py                     # 交互模式
    python test_client.py --port 3306          # 指定端口
    python test_client.py --batch test.sql      # 批量执行 SQL 文件
    python test_client.py --host 127.0.0.1      # 指定主机

支持两种协议格式:
    SQL 格式:   INSERT INTO users (name, age) VALUES ('Tom', 25)
    管道格式:   INSERT|users|name,age|Tom,25
    特殊命令:   PING / QUIT
"""

import sys
import socket
import time


class SimpleIMDBClient:
    """SimpleIMDB TCP 客户端"""

    def __init__(self, host='127.0.0.1', port=3306, timeout=5):
        self.host = host
        self.port = port
        self.timeout = timeout
        self.sock = None

    def connect(self):
        """连接服务器"""
        try:
            self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            self.sock.settimeout(self.timeout)
            self.sock.connect((self.host, self.port))
            return True, "connected"
        except Exception as e:
            return False, str(e)

    def disconnect(self):
        """断开连接"""
        if self.sock:
            try:
                self.sock.close()
            except:
                pass
            self.sock = None

    def send_command(self, command):
        """
        发送命令并接收响应

        Args:
            command: SQL 语句或管道协议命令

        Returns:
            (success, response_text) - success 表示是否收到有效响应
        """
        if not self.sock:
            return False, "not connected"

        try:
            # 发送命令（添加换行符作为消息分隔符）
            data = (command.rstrip('\n') + '\n').encode('utf-8')
            self.sock.sendall(data)

            # 接收响应（以换行符结尾）
            response = b''
            while True:
                chunk = self.sock.recv(4096)
                if not chunk:
                    break
                response += chunk
                if b'\n' in response:
                    break

            text = response.decode('utf-8').strip()
            return True, text

        except socket.timeout:
            return False, "timeout"
        except Exception as e:
            return False, str(e)


def parse_response(response):
    """解析服务器响应，返回结构化字典"""
    parts = response.split('|')

    if not parts:
        return {'status': 'UNKNOWN', 'raw': response}

    status = parts[0].upper()

    if status == 'PONG':
        return {'status': 'PONG', 'raw': response}
    elif status == 'OK':
        result = {'status': 'OK', 'raw': response}
        if len(parts) >= 2:
            result['message'] = parts[1]
        if len(parts) >= 3:
            # SELECT 结果: OK|行数|row1;row2;...
            result['row_count'] = int(parts[1])
            rows = parts[2].split(';') if parts[2] else []
            result['rows'] = []
            for row_str in rows:
                if not row_str:
                    continue
                fields = {}
                for field in row_str.split(','):
                    if '=' in field:
                        k, v = field.split('=', 1)
                        fields[k.strip()] = v.strip()
                result['rows'].append(fields)
        return result
    elif status == 'ERROR':
        result = {'status': 'ERROR', 'raw': response}
        if len(parts) >= 2:
            result['error_code'] = parts[1]
        if len(parts) >= 3:
            result['error_message'] = parts[2]
        return result
    else:
        return {'status': 'UNKNOWN', 'raw': response}


def print_response(cmd, response):
    """格式化打印命令和响应"""
    parsed = parse_response(response)

    if parsed['status'] == 'PONG':
        print(f"  -> PONG")
    elif parsed['status'] == 'OK':
        if 'rows' in parsed:
            # SELECT 结果，表格化输出
            print(f"  -> OK ({parsed['row_count']} rows)")
            if parsed['rows']:
                # 收集所有列名
                all_keys = []
                for row in parsed['rows']:
                    for k in row.keys():
                        if k not in all_keys:
                            all_keys.append(k)

                # 计算列宽
                widths = {}
                for k in all_keys:
                    widths[k] = max(len(k), max(len(str(row.get(k, ''))) for row in parsed['rows']))

                # 打印表头
                header = ' | '.join(k.center(widths[k]) for k in all_keys)
                sep = '-+-'.join('-' * widths[k] for k in all_keys)
                print(f"  | {header} |")
                print(f"  | {sep} |")

                # 打印数据行
                for row in parsed['rows']:
                    line = ' | '.join(str(row.get(k, '')).center(widths[k]) for k in all_keys)
                    print(f"  | {line} |")
        else:
            print(f"  -> OK: {parsed.get('message', '')}")
    elif parsed['status'] == 'ERROR':
        print(f"  -> ERROR [{parsed.get('error_code', '?')}]: {parsed.get('error_message', '')}")
    else:
        print(f"  -> {response}")


def interactive_mode(client):
    """交互式模式"""
    print("=" * 60)
    print("  SimpleIMDB 交互式客户端")
    print("  输入 SQL 命令或管道协议命令，输入 QUIT 退出")
    print("=" * 60)
    print()

    # 先测试连接
    ok, resp = client.send_command("PING")
    if ok and resp.strip() == "PONG":
        print("  [连接成功]")
    else:
        print(f"  [连接异常: {resp}]")

    print()

    while True:
        try:
            cmd = input("simpleimdb> ").strip()
        except (EOFError, KeyboardInterrupt):
            print("\n再见!")
            break

        if not cmd:
            continue

        if cmd.upper() in ('EXIT', 'QUIT'):
            client.send_command("QUIT")
            print("再见!")
            break

        if cmd.upper() == 'HELP':
            print("""
支持的 SQL 命令:
    CREATE TABLE table_name (col1, col2, ...)
    DROP TABLE table_name
    INSERT INTO table_name (col1, col2) VALUES (val1, val2)
    SELECT * FROM table_name [WHERE col1=val1]
    UPDATE table_name SET col1=val1 [WHERE col2=val2]
    DELETE FROM table_name [WHERE col1=val1]
    SHOW TABLES

支持的管道协议:
    CREATE|table_name|col1,col2|
    INSERT|table_name|col1,col2|val1,val2
    SELECT|table_name||

特殊命令:
    PING    - 测试连接
    QUIT    - 退出客户端
    HELP    - 显示帮助
""")
            continue

        ok, resp = client.send_command(cmd)
        if not ok:
            print(f"  [发送失败: {resp}]")
            # 尝试重连
            print("  [尝试重连...]")
            client.disconnect()
            ok, _ = client.connect()
            if ok:
                print("  [重连成功]")
            else:
                print("  [重连失败，请检查服务器状态]")
                break
        else:
            print_response(cmd, resp)


def batch_mode(client, sql_file):
    """批量执行 SQL 文件"""
    print(f"[*] 执行 SQL 文件: {sql_file}")
    print("=" * 60)

    try:
        with open(sql_file, 'r', encoding='utf-8') as f:
            lines = f.readlines()
    except Exception as e:
        print(f"[!] 无法读取文件: {e}")
        return

    passed = 0
    failed = 0
    total = 0

    for line_num, line in enumerate(lines, 1):
        line = line.strip()

        # 跳过空行和注释
        if not line or line.startswith('--') or line.startswith('#'):
            continue

        # 提取注释后的描述（格式: SQL -- 期望结果）
        comment = ''
        if '--' in line:
            sql_part = line[:line.index('--')].strip()
            comment = line[line.index('--'):].strip()
            # 如果是 # 注释风格
        else:
            sql_part = line

        if not sql_part:
            continue

        total += 1

        # 显示当前执行的命令
        display = sql_part if len(sql_part) <= 60 else sql_part[:57] + '...'
        print(f"\n[{total}] {display}")
        if comment:
            print(f"    -- {comment}")

        ok, resp = client.send_command(sql_part)
        if ok:
            print_response(sql_part, resp)

            parsed = parse_response(resp)
            if parsed['status'] == 'OK' or parsed['status'] == 'PONG':
                passed += 1
            else:
                failed += 1
                print(f"    [!] 命令执行失败")
        else:
            failed += 1
            print(f"    [!] 发送失败: {resp}")

    print("\n" + "=" * 60)
    print(f"执行完毕: 总计 {total}, 通过 {passed}, 失败 {failed}")
    print(f"通过率: {passed * 100 // max(total, 1)}%")


def main():
    """主入口"""
    host = '127.0.0.1'
    port = 3306
    batch_file = None
    timeout = 5

    # 解析命令行参数
    args = sys.argv[1:]
    i = 0
    while i < len(args):
        if args[i] == '--host' and i + 1 < len(args):
            host = args[i + 1]
            i += 2
        elif args[i] == '--port' and i + 1 < len(args):
            port = int(args[i + 1])
            i += 2
        elif args[i] == '--batch' and i + 1 < len(args):
            batch_file = args[i + 1]
            i += 2
        elif args[i] == '--timeout' and i + 1 < len(args):
            timeout = int(args[i + 1])
            i += 2
        elif args[i] in ('-h', '--help'):
            print(__doc__)
            sys.exit(0)
        else:
            i += 1

    client = SimpleIMDBClient(host=host, port=port, timeout=timeout)

    # 连接服务器
    ok, resp = client.connect()
    if not ok:
        print(f"[!] 无法连接到 {host}:{port} - {resp}")
        print("[!] 请确认 SimpleIMDB 服务器已启动")
        sys.exit(1)

    print(f"[*] 已连接到 {host}:{port}")

    try:
        if batch_file:
            batch_mode(client, batch_file)
        else:
            interactive_mode(client)
    finally:
        client.disconnect()


if __name__ == '__main__':
    main()
