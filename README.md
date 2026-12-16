中文 · [English](README.en.md)

# BootRelay

**按一下进入下载模式，长按只重启。** 用一块 ESP32 或 ESP32-S3 和一个继电器，在工作台上替你断电、按住 BOOT、上电、松手。也可以把这几个动作交给电脑、CI 或 AI 编程助手。

| ESP32-S3 与继电器 | ESP32 控制板 |
| --- | --- |
| ![接线实物](docs/s3-relay.jpg) | ![D13 和 D14 的位置](docs/esp32.jpg) |

控制器可以独立供电。电脑走有线网络也能控制同一局域网内的设备，目标板的数据线仍接烧录主机。只需要断电重启的低压设备可以不接 BOOT。

## 接线

![低电平 BOOT 接线图](docs/wiring.svg)

| 控制端 | 连接与动作 |
| --- | --- |
| GPIO13 / D13 | 开漏接目标板低有效 BOOT，目标板应有兼容 3.3 V 的上拉 |
| GPIO14 / D14 | 接高电平触发的继电器模块 IN，高电平吸合后切断供电 |
| GND | 控制板、继电器模块、目标板和两路电源负极共地 |
| COM → NC | 电源正极接 COM，常闭 NC 接目标板电源输入，NO 悬空 |

仅限低压直流。模块需带驱动电路且接受 3.3 V 控制，按模块额定电压给 VCC 供电。不要用 GPIO 直接带线圈。先断电接线，确认 USB、串口或其他电源不会绕过继电器反向供电。先测空载，再接目标板。

短按松手后断电 2 秒，在恢复供电前 100 ms 拉低 BOOT，上电 1 秒后释放。长按满 1.5 秒只断电重启一次。控制器启动时请松开它自己的 BOOT 键。

## 安装控制器

从 [Releases](https://github.com/xmz28/BootRelay/releases) 选择与**控制板**对应的合并镜像。ESP32 版面向 4 MB Flash 的 ESP32 Dev Module，S3 版面向 16 MB Quad Flash 的 ESP32-S3 DevKitC。备份旧固件，核对端口，以下两条写入命令只选一条。合并镜像从 0x0 写入，会覆盖原有配置。

```sh
python -m pip install -r requirements.txt esptool
python -m serial.tools.list_ports -v
python -m esptool --chip esp32 --port COM5 write-flash 0x0 BootRelay-v1.0.0-ESP32.bin
python -m esptool --chip esp32s3 --port COM5 write-flash 0x0 BootRelay-v1.0.0-ESP32-S3.bin
```

源码构建用 PlatformIO，在仓库根目录运行 `pio run`。两个环境的合并镜像分别在 `.pio/build/classic/` 和 `.pio/build/s3/` 下，文件名为 `firmware.factory.bin`。

## 串口与 WiFi

独立按键无需配网。串口 115200 8N1，每行一条命令。发送 `STATUS` 查询状态，`ENTER` 进入下载模式，`RESET` 仅重启，`INFO` 返回设备 ID 和 IP。

首次配网在控制器串口输入 2.4 GHz WiFi 名称和密码，之后控制器重启自动重连。把示例中的 COM5 和设备 ID 换成自己的。

```sh
python bootrelay.py pair COM5
python bootrelay.py setkey COM5
python bootrelay.py discover
python bootrelay.py status 0123456789ab
python bootrelay.py enter 0123456789ab
python bootrelay.py reset 0123456789ab
```

默认密钥为 `admin`。**接入共享网络前先修改**。持有串口的人可用 `KEY` 查看、`KEY 新密钥` 修改，支持 1–64 个不含空格的可打印 ASCII 字符。换电脑或手动修改后用 `python bootrelay.py key COM5` 显示并同步密钥，不要分享输出。密钥明文保存在本机用户目录下的 BootRelay/admin 和控制器中。

发现使用 UDP 32137 广播，控制使用 TCP 32137 和 HMAC-SHA256 认证。报文未加密，仅用于可信内网，不要映射到互联网。跨网段或禁用广播时可在控制命令末尾加 `--ip 当前IP`，仍会校验设备 ID。ACK 表示已接收，DONE 只说明控制时序结束。

## 自动烧录与 AI 接入

让 AI 助手或 CI 调用本地命令行即可。先手动验证一次目标板的烧录脚本，再将它交给 BootRelay。示例中的 `my_writer.py` 由你提供。

```sh
python flash.py 0123456789ab -- python my_writer.py --verify
```

1. 控制器切换到下载模式。无法确认完成时停止。
2. 电脑运行指定命令。脚本需要等待设备枚举、核对目标身份、写入并校验，必须设置超时，失败返回非零值。只运行可信命令。
3. 烧录工具退出码为 0 时自动重启。失败时保留现场，不自动重试。无人值守使用前应在主机侧设置任务超时、独占设备并检查启动日志。

## 兼容性与验证

这种方式适用于能切断供电并在上电时采样启动脚的设备。作为目标板，[ESP32 系列](https://docs.espressif.com/projects/esptool/en/latest/esp32s3/advanced-topics/boot-mode-selection.html) 需按具体型号核对启动脚。部分 STM32 需要将 BOOT0 拉高，需反相驱动并核对选项字节，参见 [ST AN2606](https://www.st.com/resource/en/application_note/cd00167594-stm32-microcontroler-system-memory%20-Boot-mode-stmicroelectronics.pdf)。不要直接照搬低有效接法。

两种控制板的开发版均在同一低有效目标上验证了无线进入下载模式和重启后 USB 退出。公开版使用独立的协议标识，需配套客户端。未验证所有目标板或厂商写入工具。[脱敏测试记录](docs/validation.md)
