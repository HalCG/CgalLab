#pragma once
#include <string>

// 编译链接着色器；失败时 err 为 info log，返回 0
unsigned createShaderProgram(const char* vsSrc, const char* fsSrc, std::string& err);

// 空 RGBA8 纹理（当前主路径未用贴图，保留工具函数）
unsigned createTextureRGBA(int w, int h);

// 排空并打印 glGetError（调试用；热路径勿频繁调用）
void checkGl(const char* where);
