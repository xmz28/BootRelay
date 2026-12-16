# Bench validation / 台架验证

开发版实测摘要，移除串口号、设备标识、地址和厂商信息。两块控制板先后接到同一目标板。以下为归纳记录，未执行目标固件写入。

| Controller | TCP ENTER | USB downloader appeared | TCP RESET | USB downloader disappeared |
| --- | --- | --- | --- | --- |
| ESP32-S3 | ACK → DONE | Yes | ACK → DONE | Yes |
| ESP32 | ACK → DONE | Yes | ACK → DONE | Yes |

ESP32 首次换线未共地，控制器返回 DONE，但目标 USB 未出现。补接共地后复测通过。实际自动化仍需独立确认目标状态。

The development builds were tested with one active-low target. Missing common ground caused enumeration to fail despite DONE. Connecting ground resolved it. No target firmware was written. The public builds use a separate protocol identifier. Run `python -m unittest` to test command ordering and failure handling with a mock writer.
