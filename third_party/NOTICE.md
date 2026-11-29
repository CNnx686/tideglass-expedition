# 第三方组件

游戏使用 Cocos2d-x 4.0 的场景、绘图、文字和输入接口。引擎以 MIT 许可证发布，完整 SDK 自带的各组件授权声明随运行包存放在 `licenses/cocos2d-x/`。项目自己的源代码保存在 `app/`、`domain/`、`net/`。构建时从单独的 SDK 目录编译引擎。[Cocos2d-x 官方源码](https://github.com/cocos2d/cocos2d-x/tree/cocos2d-x-4.0)

Windows 版本使用 SDK 提供的 GLEW（OpenGL 扩展加载）和 zlib（压缩数据），以及 Visual Studio 提供的 x86 C++ 运行库。Microsoft 运行库按 Visual Studio 可再发行组件条款分发。[GLEW 许可](https://glew.sourceforge.net/credits.html) · [zlib 许可](https://zlib.net/zlib_license.html) · [Microsoft 可再发行组件](https://learn.microsoft.com/en-us/visualstudio/releases/2022/redistribution)

界面以代码绘制，文字使用操作系统字体。源项目与运行包内均未嵌入第三方游戏美术或字体文件。
