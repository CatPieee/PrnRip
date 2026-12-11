"""为内存档位用例提供独立输出目录，避免重复运行和并发 CTest 互相覆盖。"""
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as folder:
    subprocess.run([sys.argv[1], folder, *sys.argv[2:]], check=True)
