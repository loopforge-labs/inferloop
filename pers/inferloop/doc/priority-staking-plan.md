# 优先权保护与占坑计划

> 背景：论文正式通知还有 2 周，需要在此之前建立可验证的优先权时间戳

---

## 一、立刻可做：arXiv 预印本（最重要）

arXiv 时间戳不可篡改，全球学术界公认的优先权建立方式。
SOSP / OSDI / EuroSys 等会议明确允许审稿期间同步发 arXiv，不违反双盲。

### 操作步骤

1. 登录 https://arxiv.org/submit
2. 分类选 **cs.DC**（Distributed, Parallel, and Cluster Computing）或 **cs.OS**
3. 上传论文 PDF（带作者名的正式版本，不是匿名版）
4. 填写标题、摘要、作者
5. 提交 → 等待 1 个工作日审核 → 公开，获得永久 arXiv ID

arXiv 上线后，任何类似工作都是你的后来者，优先权铁定。

---

## 二、同步做：GitHub 仓库建好（先 Private）

```bash
# 创建仓库（先 private，获得 commit 时间戳）
# 正式通知后改成 public
```

---

## 三、博客 vs arXiv 的定位

| 工具 | 作用 |
|------|------|
| **arXiv** | 占坑、建立优先权（必做） |
| **博客** | 传播、触达工程社区（第一篇现在可发） |
| **GitHub** | 开源信誉、可复现性 |

**博客不是占坑手段，arXiv 才是。**

---

## 四、风险评估

| 博客内容 | 被抢风险 | 原因 |
|---------|---------|------|
| 第一篇（三元困境） | 无 | 全是行业已知痛点 |
| 第二篇（TCP 类比） | 极低 | arXiv 时间戳保护 |
| 第三篇（架构） | 无（arXiv 后） | 后来者只能是"并行工作" |
| 第四篇（开源数据） | 无 | 代码 git 历史 + arXiv |

---

## 五、确认会议政策

在上传 arXiv 前，确认所投会议政策原文。
大多数表述类似：
> "Authors may post their papers to arXiv or other non-anonymous preprint servers before, during, or after the review process."

找不到明确说明时，直接邮件问 PC Chair（通常 24 小时回复）。
