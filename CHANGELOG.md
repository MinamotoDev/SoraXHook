# 0.2.0

- 同时覆盖网络国家码、SIM 国家码、槽位重载和可选的运营商 MCC/MNC/名称。
- 新增 `sim_country_iso`、`spoof_carrier`、`carrier_mcc`、`carrier_mnc`、`carrier_name` 配置。
- 配置 IPC 改为传输原始配置文本，由目标进程统一解析。
- 自检覆盖所有已安装的 getter，并逐项输出 PASS/FAIL。
- 配置解析扩展为多键白名单，保持旧配置兼容。

# 0.1.1

- 支持 ART 的 `.gnu_debugdata` 压缩符号表。
- 增加目标进程选择和国家码 API 返回值自检日志。
- 配置文件支持安装时创建及启动后重试创建。
