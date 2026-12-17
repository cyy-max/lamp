# mirror_env.py —— 编译时打印国内镜像配置提示(不影响编译)
# 真正让 PlatformIO 走国内源，推荐在你电脑上做以下之一：
#   1) 修改 ~/.platformio/platformio.ini (或 C:\Users\你\.platformio\platformio.ini)：
#        [platformio]
#        core_dir = ~/.platformio
#     并设置环境变量(见 README_国内镜像.md)
#   2) 直接把本工程 platformio.ini 里 GitHub 地址换成 jihulab 镜像(已给出示例)
Import("env")
print("\n[提示] 若下载平台/工具链慢，请按 README_国内镜像.md 配置国内镜像。\n")
