# Docs

`docs/` 目录现在只保留稳定、面向开源读者的说明文档。

历史上的审计报告、重构计划、阶段总结、开发过程记录等内部 `.md`
已从仓库清理，不再作为公开文档的一部分保留。

## 当前范围

- 当前保留路径以 Linux 为主。
- 配置系统固定为 YAML。

## 构建

常用方式：

```bash
source /path/to/inferloop/profile/profile.sh
./mk.sh
```

默认安装目录统一为：

```bash
~/work
```

本地冒烟运行：

```bash
./scripts/smoke.sh
```

结果查看：

- `~/work/smoke/results/mock_client_results.csv`
- `~/work/smoke/results/mock_overload_results.csv`
- `~/work/smoke/log/`

如果直接使用 CMake Presets：

```bash
cmake --preset linux-debug
cmake --build --preset linux-debug-build
```

## 说明策略

- `docs/` 只放对外公开、长期维护的用户文档。
- 开发中的审计、修复记录、设计草案、阶段性总结不再留在公开 `docs/`。
- 后续如果需要补充开源说明，将只新增稳定、面向使用者/贡献者的文档。
