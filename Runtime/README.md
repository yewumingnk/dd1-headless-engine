# 第一层正式包 DD1-5.8-rc89

Windows x64，使用 PATH 中的 CPython 3.13 x64 及其标准库、系统库。无需 UE、原版游戏、资产库、美术、字体、骨骼、音频、模型或第三方 Python 包。保留包内 engine，不能只拿 gateway。

统一入口是 start.cmd，等价于 python -I -S -B -X utf8 launch.py。标准输入输出是 UTF-8 JSONL。默认正常模式，每次一行请求后读取一行回应，不自动重试动作。先发 {"op":"status"}，随后可用原 new、resume、observe、slots、close 及原动作格式。正常宿主不接受测试种子。

start.cmd --test 使用隔离测试宿主，支持原 dev.prepare/dev.fork/dev.checkpoint 与包内 bookmark。例 {"op":"dev.prepare","bookmark":39} 在隔离分支回放包内教学路线到首周小镇。该路线及其种子仅用于测试，不进入正常 new 接口。

默认存储在本包 state/normal_slots 和 state/test_nodes。可显式使用 --state-dir 指定已有的同版数据目录。它只是用户数据位置，不作为代码、素材或布局搜索路径。移动时关闭宿主并保留同版完整存档。包内不附带玩家存档。

view_facts 是额外公开字段，旧消费者可忽略。提供当前场景和建筑状态、报价原因、变化标识等。缺少已证背景变体与外观阶段时返回 null 或缺失，缺图不会导致计算失败。资源路径、贴图、动作映射、音效、字体和 UI 布局由第二层自行管理。

原 v82 存档结构、规则配置和摘要口径保留。发行包版本为 DD1-5.8-rc89，engine 的规则核心及 status.version 诊断仍为 DD1-5.8-rc82，不重命名规则或改写存档指纹。正式登记以发布目录 release.json 为准；原 rc82 和旧 89 ZIP 保留回退。内部 worker/lab 模式不是外部调用接口。

支持中文、空格和正常标点，不再有英文或 48 字符门槛，不静默截断。例：先发送 {"op":"new","slot":"清风庄园"}；恢复时发送 {"op":"resume","slot":"清风庄园"}，动作必须使用最新回包中的 session、revision 和合法 action。Windows 文件名、路径、防覆盖、真实规则兼容及结算检查保留。

可选检查脚本只留在源码工作区，不作为正式包运行依赖。包内只附内置 fixtures 测试书签，不附测试生成的档或报告。可选 --io-audit 与 --deny-root 用于独立性核验，正常返回事实不依赖它们。--test-state-dir 可指定独立测试节点目录，正常档仍保存在 --state-dir。

旧 view/bind 兼容通道只保留可见实例与逻辑变体标识，不载入任何表现文件。第二层的资源映射、皮肤动作、特效、音效、控件状态和灰阶回退仍在第二层。

