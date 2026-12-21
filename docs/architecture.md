# CgalLab 架构说明

更细的算法原理见 **[算法原理与管线.md](./算法原理与管线.md)**；口述见 [oral_cards.md](./oral_cards.md)。

## 界面布局

```text
┌────────────────────────────────────┬────────────────────┐
│ 顶栏：状态 / 简统 / 显示开关        │                    │
├────────────────────────────────────┤ ImGui 工具面板     │
│ OpenGL 视口                        │ 步骤条 + 当前参数  │
│ 多网格着色/线框、诊断高亮          │ 与操作日志        │
└────────────────────────────────────┴────────────────────┘
```

相机：右键旋转、中键平移、滚轮缩放（`src/render/Camera`）。

## 数据流

```text
OBJ/OFF/STL
    │  cgal_io::loadPolygonMesh
    ▼
MeshSession（Surface_mesh + 显隐/颜色/dirty/高亮/OpLog）
    │
    ├─► src/cgal/*   只改 mesh / 产出报告（禁止 UI 依赖）
    │
    └─► MeshRenderer 半边 → 稠密 pos/nrm/idx → VBO
```

## 目录职责

| 目录 | 职责 |
|------|------|
| `src/core` | 内核 typedef、`MeshSession` 唯一状态 |
| `src/cgal` | PMP / 简化 / remesh 封装 |
| `src/render` | 相机、GL、上传与绘制 |
| `src/app` | 回调、ImGui、`runTimed` |
| `docs/` | 原理、演示数据、事故与口述 |

## 内核

默认 `Simple_cartesian<double>`。需要更稳谓词时可换 Epick。

## 高亮下标

诊断写的是**稠密**顶点/面下标（跳过 removed）。算法后 `collect_garbage()`，渲染按同样遍历序重建映射，避免半边 `idx()` 当数组下标用错位。
