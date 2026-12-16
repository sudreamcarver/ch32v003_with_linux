# V1.1 — 2026-12-16

- 所有页面的方向图标与手动、计时运行共享当前方向；转速设置支持双击换向。
- 设置菜单新增 AUTO REV：启用开关、间隔设置及返回，菜单不循环。
- TIME、SPEED、AUTO REV 连续排列，与 BACK 之间保留一行空白。
- 默认关闭，间隔默认 30 秒；范围 5～300 秒，步进 5 秒，支持断电保存。
- 自动换向仅在计时运行中生效，先停止驱动，非阻塞等待 300ms 后反向运行。
- 总时间包含停顿；暂停冻结换向间隔与停顿，恢复后继续；结束优先停机。
- 新任务重新计算间隔，手动模式仍使用双击换向。
- `A` 标记自动模式，`WAIT` 表示换向停顿，方向箭头同步更新。
- 兼容 V1.0 参数：保留原时间和转速，新增设置使用默认值。方向仍不做断电保存。

构建使用 `-Os`，Flash 11,348 字节，静态 RAM 1,120 字节，另预留 512 字节栈。
固件与匹配的调试符号在 `releases/V1.1/`，预览在 `preview/v1.1-ui.png`。
V1.0 标签及发布文件保持原样。

完整构建、方向控制回归、自动换向状态机、Flash 参数迁移、OLED 故障注入和
16 种界面状态预览检查通过。主机测试使用模拟时钟、Flash 和电机输出；本次未烧录，
300ms 停顿的机械效果仍需实物确认。

重建：`make -C filmprocesser -B -j4`。
测试：运行 `filmprocesser/tests/check_direction.py`、`check_auto_reverse.py`、
`check_settings_migration.py`、`check_display_faults.py`。
预览：`python3 filmprocesser/tests/render_ui_preview.py`（需要 Pillow）。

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
