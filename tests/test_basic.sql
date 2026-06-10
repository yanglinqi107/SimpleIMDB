-- ============================================================
-- SimpleIMDB 单机功能测试脚本
-- 用法: python test_client.py --batch test_basic.sql
-- ============================================================

-- ========== 第1组: 连接测试 ==========
PING -- 测试连接，期望 PONG

-- ========== 第2组: 建表 ==========
CREATE TABLE users (id, name, age, city) -- 创建用户表
SHOW TABLES -- 查看所有表

-- ========== 第3组: 插入数据 ==========
INSERT INTO users (id, name, age, city) VALUES (1, Tom, 25, Beijing)
INSERT INTO users (id, name, age, city) VALUES (2, Jerry, 30, Shanghai)
INSERT INTO users (id, name, age, city) VALUES (3, Alice, 28, Guangzhou)
INSERT INTO users (id, name, age, city) VALUES (4, Bob, 35, Shenzhen)
INSERT INTO users (id, name, age, city) VALUES (5, Carol, 22, Hangzhou)

-- ========== 第4组: 查询 ==========
SELECT * FROM users -- 查询全部
SELECT * FROM users WHERE id=1 -- 按 id 查询
SELECT * FROM users WHERE city=Beijing -- 按 city 查询

-- ========== 第5组: 更新 ==========
UPDATE users SET age=26 WHERE id=1 -- 更新 Tom 的年龄
SELECT * FROM users WHERE id=1 -- 验证更新

-- ========== 第6组: 删除 ==========
DELETE FROM users WHERE id=5 -- 删除 Carol
SELECT * FROM users -- 验证删除，应该只有4条

-- ========== 第7组: 建第二张表 ==========
CREATE TABLE products (id, name, price, stock) -- 创建产品表
INSERT INTO products (id, name, price, stock) VALUES (1, Laptop, 5999, 100)
INSERT INTO products (id, name, price, stock) VALUES (2, Phone, 3999, 200)
INSERT INTO products (id, name, price, stock) VALUES (3, Tablet, 2999, 150)
SELECT * FROM products -- 查询产品表

-- ========== 第8组: SHOW TABLES 验证 ==========
SHOW TABLES -- 应该显示 users 和 products

-- ========== 第9组: 删表 ==========
DROP TABLE products -- 删除产品表
SHOW TABLES -- 应该只剩 users

-- ========== 第10组: 管道协议测试 ==========
INSERT|users|id,name,age,city|6,Dave,40,Chengdu -- 管道格式插入
SELECT|users|| -- 管道格式查询

-- ========== 完成 ==========
