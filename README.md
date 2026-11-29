# 潮镜远征 · Tideglass Expedition

用手中的牌重启海岸尽头的灯塔。一章单人分支冒险，加上一场可由两台 Windows 电脑合作完成的首领战。对应《程序设计范式》期末项目选题三。

## 开始游戏

可从仓库下载 [Windows 运行包](delivery/Tideglass-win32.zip)。解压整个 `Tideglass-win32.zip`，进入 `Tideglass`，双击 `Tideglass.exe`。把同一份压缩包发给队友即可联机。保留同目录的 DLL。图形运行需要支持桌面 OpenGL 的 Windows 显卡驱动。美术图形由程序绘制，中文使用 Windows 的微软雅黑。

1. 在港口点 **单人启航**，选择一位领航员。守潮人能续盾并以盾强化攻击。萃盐师可以先施毒，再用「析晶」消耗毒层换取即时伤害。
2. 选择外湾或礁脊，与对应守卫交战。先看敌人意图，再点击卡面出牌。左上角数字是费用，卡面会标出作用于敌方或自身。点 **结束我的回合** 后结算。**战斗日志** 可以翻阅效果先后顺序。
3. 打赢后从三张补给牌中选一张，补满生命，把新牌带入镜核战。击败首领显示远征成功。也可以从结算页重开或返回港口。战斗中的 **返回港口** 会结束当前航行。
4. 主菜单 **航行手册** 可随时查阅基础规则。

## 两台电脑合作

两台 Windows 电脑使用同一版本，连接同一局域网。房主点 **双人联机 → 创建局域网房间**，把准备室显示的局域网 IPv4 告诉队友。若有多个网卡地址，选两台电脑共同连接的 Wi-Fi 或以太网地址。也可用 `ipconfig` 查看。

客机在 **双人联机** 页面用主键盘输入地址，如 `192.168.1.10`，点 **连接房间**。进入同一房间后，两人分别选角并点 **准备出战**。每轮按房主、客机、镜核的顺序行动。两人各有手牌和能量，消灭同一镜核即胜。倒下的队员跳过行动，全部倒下则失败。

游戏使用 TCP **47631**。若连接超时，检查两台电脑的网络、房主 IPv4 和 Windows 防火墙的专用网络入站许可。访客 Wi-Fi 可能开启客户端隔离。断线后可回到房间入口重新建房，开始新的一局。单机功能可离线使用。

## 从源码构建

环境为 Windows 10/11、Visual Studio 2022（含“使用 C++ 的桌面开发”、x86 MSVC、Windows SDK、CMake/Ninja）、PowerShell 和 Cocos2d-x **4.0**。SDK 与自编源码分目录保存。桌面游戏采用 Win32 x86 Release，与官方预编译库匹配。

从仓库根目录运行以下命令。脚本检查官方 SDK 归档哈希、配置、编译、运行测试并打包。首次下载约 284 MB。

```powershell
.\scripts\build.ps1
```

已有完整官方 SDK 时可以复用本地副本。

```powershell
.\scripts\build.ps1 -CocosRoot 'C:\SDKs\cocos2d-x-4.0' -Jobs 4
.\dist\Tideglass\Tideglass.exe
```

输出包位于 `dist/Tideglass-win32.zip`。只验证规则和真实套接字测试时，在已安装 CMake 的 Windows 开发环境运行：

```powershell
cmake -S . -B build-core -DTIDEGLASS_BUILD_GAME=OFF
cmake --build build-core --config Release --parallel
ctest --test-dir build-core -C Release --output-on-failure --no-tests=error
```

## 实现与答辩材料

| 入口 | 内容 |
| --- | --- |
| [开发与验收](docs/开发与验收.md) | 功能优先的设计、规则、对象交互、可更新看板和 Goal 迭代流程 |
| [战斗核心](domain/Combat.cpp) | 两角色、三敌人、八种卡、抽弃牌、伤害与遗物结算 |
| [局域网房间](net/Room.cpp) | 两人准备、权威房主、有序指令、连接生命周期 |
| [图形场景](app/Main.cpp) | 港口、选角、航线、战斗、奖励、结算和房间 |
| [自动测试](tests/) | 规则边界、真实 TCP 双人协作 |
| [AI 使用报告与台账](docs/AI使用报告.md) | 生成模块、使用范围、验证与实际成员复核 |
| [第三方来源与许可](third_party/NOTICE.md) | Cocos2d-x 与随包分发的运行依赖 |

课程登记需由团队在 2026 年 12 月 6 日之前完成。人类成员按实际承担的开发或验证任务提交记录，使用 AI 的成员需理解并能解释相应模块。
