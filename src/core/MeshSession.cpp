#include "core/MeshSession.hpp"
#include "cgal/MeshIO.hpp"

#include <cmath>
#include <filesystem>

void MeshSession::setActiveIndex(int i) {
    // 越界则回退到 0 或 -1，避免 UI 单选指空
    if (i < 0 || i >= static_cast<int>(entries_.size())) {
        active_ = entries_.empty() ? -1 : 0;
        return;
    }
    active_ = i;
}

MeshEntry* MeshSession::active() {
    if (active_ < 0 || active_ >= static_cast<int>(entries_.size())) return nullptr;
    return &entries_[static_cast<std::size_t>(active_)];
}

const MeshEntry* MeshSession::active() const {
    if (active_ < 0 || active_ >= static_cast<int>(entries_.size())) return nullptr;
    return &entries_[static_cast<std::size_t>(active_)];
}

float MeshSession::nextPaletteColor(int i, int channel) {
    // channel: 0=R 1=G 2=B；按加载序号轮换，方便多模型区分
    static const float pal[][3] = {
        {0.72f, 0.76f, 0.82f},
        {0.85f, 0.55f, 0.45f},
        {0.45f, 0.75f, 0.55f},
        {0.55f, 0.60f, 0.90f},
        {0.90f, 0.75f, 0.35f},
        {0.75f, 0.50f, 0.85f},
    };
    const int n = static_cast<int>(sizeof(pal) / sizeof(pal[0]));
    return pal[((i % n) + n) % n][channel];
}

bool MeshSession::loadFile(const std::string& path, std::string& err) {
    Mesh mesh;
    if (!cgal_io::loadPolygonMesh(path, mesh, err)) return false;

    MeshEntry e;
    try {
        e.name = std::filesystem::path(path).filename().string();
    } catch (...) {
        e.name = path;
    }
    e.mesh = std::move(mesh);
    e.visible = true;
    e.dirty = true; // 新网格必须上传 GPU
    const int idx = static_cast<int>(entries_.size());
    e.color[0] = nextPaletteColor(idx, 0);
    e.color[1] = nextPaletteColor(idx, 1);
    e.color[2] = nextPaletteColor(idx, 2);
    entries_.push_back(std::move(e));
    active_ = idx; // 新加载的成为当前操作对象
    return true;
}

bool MeshSession::exportActive(const std::string& path, std::string& err) const {
    const MeshEntry* e = active();
    if (!e) {
        err = "no active mesh";
        return false;
    }
    return cgal_io::savePolygonMesh(path, e->mesh, err);
}

void MeshSession::clearHighlights(int index) {
    auto clearOne = [](MeshEntry& e) {
        e.highlightEdges.clear();
        e.highlightFaces.clear();
        e.dirty = true; // 清高亮也要重传 line/面高亮缓冲
    };
    if (index < 0) {
        for (auto& e : entries_) clearOne(e);
        return;
    }
    if (index < static_cast<int>(entries_.size())) clearOne(entries_[static_cast<std::size_t>(index)]);
}

void MeshSession::markDirty(int index) {
    if (index < 0) {
        for (auto& e : entries_) e.dirty = true;
        return;
    }
    if (index < static_cast<int>(entries_.size())) entries_[static_cast<std::size_t>(index)].dirty = true;
}

void MeshSession::pushLog(OpLog log) {
    logs_.push_back(std::move(log));
    // 环形截断：只留最近 200 条，防止面板内存涨
    if (logs_.size() > 200)
        logs_.erase(logs_.begin(), logs_.begin() + static_cast<std::ptrdiff_t>(logs_.size() - 200));
}
