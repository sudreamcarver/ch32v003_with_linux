# V1.0 — 2026-12-15

本版本冻结当前 CH32V003 冲片转台固件与 UI 方案。

- 复古七段数字，右上角反白文字状态，旋转箭头标识转速。
- 底部采用按键动作图标配简短文字；单点为单击，双点为双击，横线为长按。
- 时间调节步进 5 秒；设置菜单到达边界后停止，不循环跳转。
- 编码器按每格两个正交跳变解码。
- OLED 通信失败立即终止本轮刷新，保留刷新请求；恢复总线后重试，失败重试间隔 100 ms。

## 构建与验证

使用项目 Makefile，优化级别 `-Os`，未开启 LTO。执行完整重编译及
`python3 filmprocesser/tests/check_display_faults.py`，构建和主机故障注入测试通过。
UI 已检查 17 种页面/数值状态，预览见 `preview/icon-ui.png`。

- Flash 烧录数据：10,196 字节。
- 静态 RAM：1,124 字节；另预留 512 字节栈。
- 发布固件：`releases/V1.0/main.bin`、`main.hex`。
- 校验值：`releases/V1.0/SHA256SUMS`。

此次版本提交没有烧录硬件。OLED 恢复逻辑仍需实机复测；最初 I²C 错误的
触发原因尚未确认。现场证据和验证边界见 `debug/README.md`。

## 重建

在仓库根目录执行 `make -C filmprocesser -B -j4`。
发布时的 ELF 一并保存在 `releases/V1.0/main.elf`，供调试符号匹配使用。
