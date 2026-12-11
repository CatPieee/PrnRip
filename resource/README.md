# 本地资源（素材不入库）

仓库只保存本说明、`modes/*.json` 和 `presets/*.json` 手写配置；图片、ICC、PRN、商业方案及压缩包留在本机。`.gitignore` 只忽略，不会打包、移动或删除它们。

| 本地路径 | 用途 | 缺少时如何处理 |
|---|---|---|
| `icc/srgb.icc` | 既有颜色回归的源 profile | 从项目协作者处单独获取原始测试资源 |
| `icc/cmyk.icc` | 菜单/GUI 默认 CMYK 输出 profile、固定数值回归 | 同上；任意其他 CMYK profile 不能替代固定数值基线 |
| `LenaRGB.bmp` | 现有 GUI/菜单/真实图回归输入 | 单独提供；自己的图可用于手动演示，但不等同于该回归 |
| `modes/*.json` | schema 1 栅格模式示例 | 已入库 |
| `presets/*.json` | 关联模式和本地输出 ICC | 已入库；引用 ICC 需另备 |
| `打印计划管理/`、`neoStampa RIP out/` | 商业对照调查 | 可选；不影响正常编译 |

两份固定 ICC 的 SHA-256 见 [IMPORT.json](../libs/colorcontrol/IMPORT.json)。不要把随便生成的 sRGB 或 CMYK 文件改名后当成同一数值基线。开发者可以显式传自己的 `--source-icc` 和 `--printer-icc` 运行作业；目标 ICC 必须是 CMYK 输出 profile。BMP 无嵌入 ICC 时，需要明确指定源 ICC 或显式同意 sRGB 回退。

克隆源码后，即便依赖齐全可编译，也不代表测试素材已就绪。完整颜色/GUI 回归需要上述本地三项资源。测试内的小型 PNG/BMP/TIFF/JPEG 大多由脚本动态生成，不需要上传原图。
