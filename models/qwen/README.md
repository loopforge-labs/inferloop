# 模型权重说明（Model weights）

本目录在仓库中**不含权重文件**（免费 gitee/github 无法承载 GB 级文件）；
构建 / 运行前请先执行对应下载脚本（脚本自动校验 SHA-256）：

- **7B Q4 LLAMA（默认体验镜像）**：`scripts/download_model_qwen7b_q4.sh`
  - Qwen2.5-7B-Instruct Q4_K_M（GGUF，约 4.4 GB）
  - 权重 SHA-256：`7376371b5fb12633c2d9fd4805c8312538072a59c1929db40c7d95794becab76`
- **0.5B F16 资格包**：`scripts/download_model.sh`
  - Qwen2.5-0.5B-Instruct F16（约 943 MB）

Qwen2.5 系列权重为 **Apache License 2.0**。权重不属于 InferLoop 软件本体，
请遵守原始模型许可证。下载完成后，`docker compose build` 会把权重烘焙进镜像层；
`qwen2-artifact-manifest.yaml` 记录了 SHA-256 身份约束，运行时校验。
