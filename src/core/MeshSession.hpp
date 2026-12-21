#pragma once

#include "core/MeshTypes.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

// 一次算法/IO 操作的记录（面板「操作日志」+ 对照实验素材）
struct OpLog {
    std::string name;   // 如 "remesh_global" / "diagnose_all"
    std::string params; // 人可读参数摘要
    double ms = 0.0;    // 墙钟耗时
    std::string msg;    // 成功细节或失败原因
};

// 场景中的一个网格实例
struct MeshEntry {
    std::string name; // 一般用文件名，列表显示
    Mesh mesh;        // CGAL Surface_mesh（半边 + 点）
    bool visible = true; // false 则不绘制、不进 sceneBounds
    float color[3] = {0.72f, 0.76f, 0.82f}; // 着色底色 RGB
    bool dirty = true; // true → 下次 syncSession 重新 upload GPU

    // 诊断/选中高亮（稠密下标，与 MeshRenderer 展开顺序一致）
    // highlightEdges[i] = {denseV0, denseV1}，画成红线
    std::vector<std::array<std::uint32_t, 2>> highlightEdges;
    // highlightFaces[i] = 稠密面下标，画成橙色三角
    std::vector<std::uint32_t> highlightFaces;

    // 局部 remesh 选区（稠密面下标）；选球后也会拷到 highlightFaces 预览
    std::vector<std::uint32_t> selectedFaces;
};

// =============================================================================
// MeshSession：应用唯一几何状态容器
//
// UI / 渲染只通过本类读写网格列表，不直接 new Mesh。
// 算法函数拿 Mesh&（active()->mesh）原地修改，再 markDirty。
// =============================================================================
class MeshSession {
public:
    std::vector<MeshEntry>& entries() { return entries_; }
    const std::vector<MeshEntry>& entries() const { return entries_; }

    int activeIndex() const { return active_; } // -1 表示无
    void setActiveIndex(int i);
    MeshEntry* active();
    const MeshEntry* active() const;

    // 追加加载；成功则 active_ 指向新条目
    bool loadFile(const std::string& path, std::string& err);
    bool exportActive(const std::string& path, std::string& err) const;

    // index < 0：对全部 entry 操作
    void clearHighlights(int index = -1);
    void markDirty(int index = -1);

    void pushLog(OpLog log); // 超过 200 条丢弃最旧
    const std::vector<OpLog>& logs() const { return logs_; }
    void clearLogs() { logs_.clear(); }

    // 最近一次诊断全文（面板可滚动复制）
    std::string lastReport() const { return lastReport_; }
    void setLastReport(std::string r) { lastReport_ = std::move(r); }

    // remesh 前后边长直方图文本
    std::string edgeLengthReport() const { return edgeLenReport_; }
    void setEdgeLengthReport(std::string r) { edgeLenReport_ = std::move(r); }

private:
    std::vector<MeshEntry> entries_;
    int active_ = -1;
    std::vector<OpLog> logs_;
    std::string lastReport_;
    std::string edgeLenReport_;

    // 多网格调色板：按加载序号取色，避免全灰
    static float nextPaletteColor(int i, int channel);
};
