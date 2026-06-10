import os
import shutil
import chardet
import argparse

# 容易误判的编码（中文系统统一当作 GBK）
WRONG_ENCODINGS = {"cp1250", "cp1251", "cp1252", "ISO-8859-1", "ISO-8859-2", "ascii"}

# 获取当前脚本自身文件名（用于跳过自己）
SELF_FILENAME = os.path.basename(__file__)

def safe_decode(raw_data):
    detect = chardet.detect(raw_data)
    enc = detect["encoding"]
    if enc in WRONG_ENCODINGS:
        enc = "gbk"
    if not enc:
        enc = "gbk"
    try:
        return raw_data.decode(enc), enc
    except:
        return raw_data.decode("gbk"), "gbk"

def convert_file(file_path, target_encoding, backup=False):
    # 跳过脚本自身文件
    fname = os.path.basename(file_path)
    if fname == SELF_FILENAME:
        print(f"⏭️  跳过自身文件：{fname}")
        return True

    try:
        with open(file_path, "rb") as f:
            raw = f.read()

        text, source_enc = safe_decode(raw)
        target_enc = target_encoding.lower()

        if source_enc.lower() == target_enc:
            print(f"✅ 已是 {target_enc}，跳过：{fname}")
            return True

        # 备份
        if backup:
            bak_path = file_path + ".bak"
            if not os.path.exists(bak_path):
                shutil.copy2(file_path, bak_path)
                print(f"📌 已备份：{fname}.bak")

        # 写入新编码
        with open(file_path, "w", encoding=target_enc, newline="") as f:
            f.write(text)

        print(f"✅ 转换成功：{source_enc} → {target_enc} | {fname}")
        return True

    except Exception as e:
        print(f"❌ 失败：{fname} | {str(e)}")
        return False

def restore_file(bak_path, keep_bak=False):
    try:
        original = bak_path[:-4]
        shutil.copy2(bak_path, original)
        print(f"♻️  已还原：{os.path.basename(original)}")

        if not keep_bak:
            os.remove(bak_path)
            print(f"🗑️  已删除备份：{os.path.basename(bak_path)}")
        return True
    except:
        print(f"❌ 还原失败：{bak_path}")
        return False

def process_path(path, target_enc=None, exts=None, recursive=False, backup=False, restore=False, keep_bak=False, clean_bak=False):
    exts = [e.strip().lower() for e in (exts.split(",") if exts else [])]

    # 清理备份
    if clean_bak:
        for root, _, files in os.walk(path):
            for f in files:
                if f.lower().endswith(".bak"):
                    full = os.path.join(root, f)
                    os.remove(full)
                    print(f"🗑️  删除备份：{f}")
        return

    # 还原模式
    if restore:
        if os.path.isfile(path):
            restore_file(path, keep_bak)
        else:
            for root, _, files in os.walk(path):
                for f in files:
                    if f.lower().endswith(".bak"):
                        restore_file(os.path.join(root, f), keep_bak)
        return

    # 转换单个文件
    if os.path.isfile(path):
        convert_file(path, target_enc, backup=backup)
        return

    # 转换目录
    for root, _, files in os.walk(path):
        for fname in files:
            full = os.path.join(root, fname)

            # 跳过脚本自己
            if fname == SELF_FILENAME:
                continue

            # 后缀过滤
            if exts and not any(fname.lower().endswith(e) for e in exts):
                continue

            convert_file(full, target_enc, backup=backup)

        if not recursive:
            break

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="编码转换工具（GBK ↔ UTF-8）中文专用 | 默认不递归、不备份")
    parser.add_argument("path", help="文件或目录路径")
    parser.add_argument("-e", "--encoding", choices=["utf-8", "gbk"], help="目标编码 utf-8 / gbk")
    parser.add_argument("--ext", help="只处理指定后缀，如：.txt,.csv")
    parser.add_argument("--recursive", action="store_true", help="递归处理子目录")
    parser.add_argument("--backup", action="store_true", help="转换前备份为 .bak")
    parser.add_argument("--restore", action="store_true", help="从 .bak 还原")
    parser.add_argument("--keep-bak", action="store_true", help="还原后保留备份")
    parser.add_argument("--clean-bak", action="store_true", help="删除所有 .bak 备份")

    args = parser.parse_args()
    process_path(
        path=args.path,
        target_enc=args.encoding,
        exts=args.ext,
        recursive=args.recursive,
        backup=args.backup,
        restore=args.restore,
        keep_bak=args.keep_bak,
        clean_bak=args.clean_bak
    )
    print("\n🎉 操作完成！")