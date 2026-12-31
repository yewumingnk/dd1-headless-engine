# 暗黑地牢 1 · DD1 Headless Engine

**用 Python 跑一场《暗黑地牢 1》的教学战斗，把每一步的观察、合法动作和结果保存为训练样本。** 引擎通过标准输入输出通信，无需启动游戏、安装 UE、读取屏幕或调用在线模型。

[下载独立包 rc89](https://github.com/yewumingnk/dd1-headless-engine/releases/download/DD1-5.8-rc89/DD1-5.8-rc89.zip) · [下载含示例的源码](https://github.com/yewumingnk/dd1-headless-engine/archive/refs/heads/main.zip) · [训练路线](TRAINING.md) · [与原版的差距](#与原版的差距)

> **适用范围**　这是自研模拟环境。可以接入自己的策略、采样、训练和回放，仓库不含训练好的模型、优化器或原版校验服务。模拟器里的胜率不能直接当作原版胜率。

## 五分钟跑通

已验证环境为 **Windows x64、CPython 3.13 x64**。运行和采样只用 Python 标准库及包内的 Battle.exe，无须 pip 安装。其他系统和 Python 版本尚未验证。

### 路线 A · 想采集 AI 训练数据

下载上面的**含示例源码**，解压，在能同时看到 Runtime 和 examples 的目录打开 PowerShell。也可以直接克隆仓库。

~~~powershell
git clone https://github.com/yewumingnk/dd1-headless-engine.git
cd dd1-headless-engine
~~~

已经下载源码的读者直接从这里开始。

~~~powershell
python --version
python -B -X utf8 examples/one_step.py
python -B -X utf8 examples/collect.py
~~~

第一条示例会开档、移动、关闭并恢复，看到 **Resume OK** 就说明通信和存读档可用。第二条示例会生成 **tutorial.jsonl**。两者都用临时存档，不碰你的正常庄园。

本次在 rc89 上的默认采样输出如下。数字从 0 开始，教学战斗结束后还会回到探索阶段。

~~~text
0 field move -> field
1 field move -> field
2 field move -> field
3 field battle -> combat
4 combat skill -> combat
5 combat skill -> field
6 transitions -> tutorial.jsonl
~~~

想看第一次出招时可选哪些动作，在同一目录执行：

~~~powershell
python -X utf8 -c "import json; r=json.loads(open('tutorial.jsonl', encoding='utf-8').readlines()[4]); print(r['actions']); print(r['action'])"
~~~

再次采样请更换文件名，例如 `python -B -X utf8 examples/collect.py --out second.jsonl`。示例不会覆盖旧数据。默认只走 6 步，换文件名重复跑同一路线不会自动产生多样化数据。

### 路线 B · 只下载了正式运行包

解压 **DD1-5.8-rc89.zip**，进入有 start.cmd 和 launch.py 的目录。运行 `.\start.cmd`，它会安静等待输入。下面的命令每次粘贴一行，收到回应后再输入下一行。

~~~jsonl
{"op":"status"}
{"op":"list"}
{"op":"new","slot":"第一局"}
{"op":"observe"}
~~~

若已有同名档，把 new 换成 resume。查看档名用 `{"op":"slots"}`，关闭当前庄园用 `{"op":"close"}`。默认保存到 state 目录。结束服务可关闭终端。

正式 ZIP 没有 examples 文件夹。若要直接采样，可把 [collect.py](https://raw.githubusercontent.com/yewumingnk/dd1-headless-engine/main/examples/collect.py) 另存为 collect.py，放到 start.cmd 同目录，然后执行：

~~~powershell
python -B -X utf8 collect.py --runtime . --out tutorial.jsonl
~~~

## 把自己的 AI 接进来

[采样器](examples/collect.py)里最值得先改的是 **choose(obs, actions, visited)**。它返回当前候选列表的下标。教学策略优先走没去过的格子，遇敌就进战，再选第一个可用技能。直接一直选 actions[0] 会在教学走廊里来回走。

### 1. 每次只选当前允许的动作

开局一次真实响应的动作列表为：

~~~json
[["move","coAB/0"],["dim"],["bag"]]
~~~

如果模型选择下标 0，客户端就把第一项原样提交。以下是 [one_step.py](examples/one_step.py) 内部的调用方式，request 负责一发一收。

~~~python
i = 0  # 改成模型从本帧候选中选出的下标
after = request(session=frame["session"],
                revision=frame["revision"],
                action=frame["actions"][i])
~~~

动作请求只有这三个字段，不加 op。每次重新读取 actions。技能和目标共同构成一个动作，同一技能可以有多个合法目标。**别把下标 0 永久解释为攻击，也别固定动作数量。** 恢复后使用新回包的 session 和 revision。遇到超时或拒绝先查询 observe，确认状态后再决策。

### 2. 理解每行样本

| 字段 | 训练时怎么用 |
|---|---|
| obs / next_obs | 动作前后选取的公开特征。教学示例只取位置、队伍、敌人、阶段等；做经营时需补充资源、任务和设施等公开字段 |
| actions / next_actions | 当前与下一步的候选列表，用于动作打分或生成掩码 |
| index / action | 本次选择的下标及动作原文。始终满足 actions[index] == action |
| terminated | 整档进入 ending。读 next_obs.ending 判断结果 |
| truncated | 达到采样步数上限或示例策略停下。不能当成团灭或战役失败 |

**两个容易读错的数值。** 战斗单位 hp 和 max_hp 采用 [10,000 倍定点数](Native/src/book.hpp)，120000 表示 12 点生命。压力等其他字段不能照搬这个比例。多目标守护用 guard_targets 与 guarded_by，旧 guarding 可能只显示第一条。

### 3. 先模仿，再做强化学习

**第一轮先跑通数据流。** 把 choose 换成人类选择、规则专家或教师模型。让教师只看当时可见的信息，输出候选下标。保存候选及选择结果，剔除非法请求。教学脚本的 6 行数据只适合检查接线，不能据此训练出可靠打法。

**训练一个给候选打分的小模型。** 把每个候选与当前观察配成一对，编码动作类型、技能属性、施放者和目标的站位、生命比例与状态。对同一帧所有候选分别打分，用教师选中的 index 做交叉熵监督。不同长度的候选列表补齐后，先屏蔽填充位再归一化。下面是训练器伪代码，模型和特征编码由使用者实现。

~~~python
scores = [model(encode(row["obs"], a)) for a in row["actions"]]
loss = -log_softmax(scores)[row["index"]]
optimizer.zero_grad()
loss.backward()
optimizer.step()
~~~

**再用模型自己玩。** 采样时按分数分布选动作，评估时可选最高分。强化学习需要自己定义 reward，示例没有给治疗、击杀或存活动作固定加分。先选一个明确任务，例如在首战后记录胜负、死亡和剩余生命，再扩展到远征收益和整档胜败。单场战斗结束、撤退或团灭都可能仍允许继续经营。遇到未知状态或无动作时保留记录，和正常失败分开统计。

并行时每个环境使用独立进程和独立的 --state-dir。训练与评估按庄园和路线分组，避免同一书签的近似分支跨集合。不要把会话标识、调试种子、私有存档或未来信息喂给策略。

## 项目的训练目标

长期挑战是**血月无光**。先从正常教学学会行动，再尝试更难的约束。我们计划用人类和社区经验指导大模型筛选示范，由小模型负责高频决策。开局专项练生存，终局从通关要求倒推队伍与资源条件，中期让策略自己探索如何抵达。最终以整档评估检验局部最优是否值得。

血月和无光是两个独立约束。默认示例是本体教学，未自动开启血月或执行无光挑战。详见[分段训练、评估及双引擎对照方案](TRAINING.md)。

## 与原版的差距

rc89 可以独立计算本体和官方单机扩展中的多类战斗、探索和庄园操作。默认本体 15 职，官方单机扩展全开 20 职；同档扩展只追加。《屠夫马戏团》和联机竞技不在范围内。下表列出对训练影响较大的已知边界。

| 范围 | 目前的差距 | 对策略评估的影响 |
|---|---|---|
| 地图、随机与怪物 AI | 随机地图为自研生成；并列选靶、治疗偏好、尸体优先级和随机消耗顺序未完全校准 | 同种子未必同图或同结果，应分条件比较样本分布 |
| 战斗与技能 | 部分群攻、死亡、复活、传送和状态继承的先后仍待核实。庭院 Average Feed Debuff、Tongue Hit 和农场 red seed attack heal 缺完整计算依据 | 不能把某一次极限反杀直接当作原版稳定打法 |
| 编队与探索 | 本体 8 行、扩展 9 行编队引用尚待核实。部分固定格可能返回 unsupported 或 blocked | 将环境阻塞独立记录，不能直接计作策略输局 |
| 经营与 DLC | 4 条扩展城镇事件尚未完整接通，其中 the_lights、shard_hungry 有正权重。血咒传播、失踪装备及部分建筑效果待校准 | 长期资源和名册损耗可能出现偏差 |
| 难度与结局 | 当前最高难度按 86 周、12 死，血月按 100 周、16 死。终战胜利与限死、限周同时触发时的判定顺序待原版确认 | 临界回合请单列复核。受控终战通过不等于自然养成全程通关 |

**建议报告结果时写清**包版本、难度、扩展、策略、样本数、胜负、截断和阻塞次数。原版独立对照环境不随本仓库发布，双引擎抽检仍是后续计划。

## 常见问题

| 现象 | 处理 |
|---|---|
| status 返回 rc82 | 正常。发布包为 DD1-5.8-rc89，规则核心仍为 rc82，接口 L1-89.1，存档 v82 |
| 启动后没窗口、没提示 | 服务通过 UTF-8 JSONL 交互。输入一行 status 请求，或运行上面的 Python 示例 |
| 存档名被占用 | 用 resume 恢复，或用新名字开档。默认不会覆盖已有庄园 |
| 找不到 Battle.exe 或规则 | 完整解压正式包，保留 engine、gateway、fixtures 的相对位置。不要单独复制 launch.py |
| 想编译或换平台 | [Native](Native/) 包含 C++ 源码和必要头文件。原构建脚本采用本机 LocalAIHub、MSVC 和 Windows SDK；没有验证跨平台构建。运行预编译包不需要这些工具 |

正式包 SHA-256 可用 PowerShell 的 `Get-FileHash .\DD1-5.8-rc89.zip -Algorithm SHA256` 核对。

~~~text
5a49f5e301e794b7102ef27e25f5ede2c5f1e504aa2575ac3faed0e9c43dd5b3
~~~
