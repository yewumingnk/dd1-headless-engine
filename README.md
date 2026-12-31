# DD1 无画面计算内核

**DD1-5.8-rc89** · Windows x64 · CPython 3.13 x64 · UTF-8 JSON Lines

为策略研究提供可独立运行的游戏环境。外部程序读取当前观察和合法动作，提交一个选择，由同一套内核完成战斗、探索、经营与战役结算。运行无需 UE、原版安装目录、美术、模型或第三方 Python 库。

[下载正式包](https://github.com/yewumingnk/dd1-headless-engine/releases/tag/DD1-5.8-rc89) · [训练思路与双引擎对照](TRAINING.md) · [单步交互示例](examples/one_step.py)

## 先跑一次

克隆仓库后，在根目录执行以下命令。示例只在临时目录创建一个庄园，读取合法动作，走一步，再重新读档核对行动序号与可选动作。不会启动训练。

~~~powershell
python -B -X utf8 examples/one_step.py
~~~

若只下载正式 ZIP，解压后进入同名目录运行 start.cmd。窗口安静等待输入是正常状态。逐行发送，读完一条响应再发下一条。

~~~json
{"op":"status"}
{"op":"list"}
{"op":"new","slot":"第一局"}
{"op":"observe"}
~~~

重开已有庄园使用 {"op":"resume","slot":"第一局"}。动作请求只含 session、revision、action，前两项来自最新回包，第三项原样取自 actions。每次根据新回包重新选择。遇到拒绝或超时先查状态，避免重复提交。旧会话身份不能沿用。默认写入包内 state，批量实验时可为各进程指定独立的 --state-dir。

## 仓库内容

- Runtime/ 取自正式 ZIP，含 Python 宿主、规则、内置测试书签和可直接运行的 Battle.exe。只拷贝这整个目录即可运行。
- Native/ 是配套 C++ 战斗源码、生成表及必要头文件。原构建脚本面向项目本机 LocalAIHub 受管环境，依赖 MSVC 与 Windows SDK。普通使用不需要编译。未声称在其他机器上从零重建全部原始规则。
- examples/ 提供最小进程通信示例。正式 ZIP 保持原封版，不包含仓库新增的文档和示例。

## 版本与边界

包版本 rc89，接口 L1-89.1，存档格式 v82。status.version 返回规则核心 DD1-5.8-rc82，属预期。默认本体，单机 DLC 按庄园追加，《屠夫马戏团》不在范围内。

当前可用于环境接入、决策采样和策略回放验证。尚未完成原程序全机制校准、异机验证、长期吞吐验收或正式 AI 训练。没有随仓库提供训练权重、原版程序、UE 工程、用户档或原版对照服务。

正式 ZIP 的 SHA-256 为
~~~text
5a49f5e301e794b7102ef27e25f5ede2c5f1e504aa2575ac3faed0e9c43dd5b3
~~~
