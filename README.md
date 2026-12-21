# CgalLab

基于 CGAL 的表面网格小工具：ImGui + GLFW + glad 壳，支持多网格 IO、统计/法向、诊断高亮、清洗（去小壳/填洞/光顺/简化）、各向同性 remesh 与边长分布。

几何算法在 `src/cgal/`，**禁止**依赖 ImGui/GLFW。

## 依赖

| 项 | 路径 |
|----|------|
| 工具链 | `%USERPROFILE%\Downloads\w64devkit` |
| CGAL + Boost（推荐） | `%USERPROFILE%\Downloads\cgal_deps\CGAL-6.0.1` + `boost_1_86_0` |
| GLFW / ImGui / glad | `third_party/` |

当前构建走 **Simple_cartesian&lt;double&gt; + Boost multiprecision 后端**（无 GMP），够跑本仓库 PMP 功能。

## 编译

```bat
build_mingw.bat
```

产物：

- `build_mingw\CgalLab.exe` — 交互工具
- `build_mingw\CgalLabSmoke.exe` — 无头管线冒烟测试

## 运行 / 测试

```bat
build_mingw\CgalLab.exe assets\spot.obj
build_mingw\CgalLabSmoke.exe assets\spot.obj
build_mingw\CgalLabSmoke.exe assets\holey_cube.off
```

控件：**右键**旋转，**中键**平移，滚轮缩放，**F** 适配，**W** 显示模式，**Ctrl+Q** 退出。

界面：顶栏（状态/简统/显示）+ 右侧工具面板（加载 → 统计 → 法向 → 诊断 → 清洗 → 简化 → Remesh → 日志）。

## 功能

1. **加载** — OBJ/OFF/STL、多网格显隐/着色、导出  
2. **统计 / 法向** — 体检指标、计算法向、统一朝向、翻转  
3. **诊断** — 边界 / 非流形 / 退化 / 自交高亮 + 报告  
4. **清洗** — 去小壳、填洞、光顺  
5. **简化** — 边折叠  
6. **Remesh** — 全局/局部（球选）+ 边长分布  

## 文档

- `docs/演示数据与阶段.md` — 测哪个功能加载哪个网格  
- `docs/网格基础概念.md` — 流形/非流形/边界/CC/法向等直觉  
- `docs/算法原理与管线.md` — 算法本质、管线顺序、事故卡  
- `docs/数据状态与事故记录.md` — 实操翻车案例  
- `docs/architecture.md` — 分层与数据流  
- `docs/oral_cards.md` — 口述卡  
