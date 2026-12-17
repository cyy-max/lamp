#!/usr/bin/env bash
# 一键编译脚本：装 PlatformIO(国内 pip 源) -> 编译 -> 输出 bin 路径
set -e
cd "$(dirname "$0")"
echo "==> 安装/更新 PlatformIO Core (腾讯 pip 镜像)"
pip install -i https://mirrors.cloud.tencent.com/pypi/simple -U platformio || \
  pip install -i https://pypi.tuna.tsinghua.edu.cn/simple -U platformio

echo "==> 开始编译 (ESP32-C3 SuperMini)"
pio run

BIN=".pio/build/esp32c3_supermini/firmware.bin"
if [ -f "$BIN" ]; then
  echo "==> 编译成功!"
  echo "    firmware.bin : $(pwd)/$BIN"
  echo "    同目录还有 bootloader.bin / partitions.bin"
  echo "    烧录: pio run -t upload   或   esptool.py write_flash 0x10000 $BIN"
else
  echo "!! 未找到 firmware.bin，请检查上面的编译输出"
  exit 1
fi
