#include "app/Application.hpp"

#include <glad/glad.h>
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <cstdio>
#include <string>

// GLFW 回调是 C 函数，用静态指针转到 Application 成员
static Application* gApp = nullptr;

static void framebuffer_size_callback(GLFWwindow*, int w, int h) {
    if (gApp) gApp->onFramebufferResize(w, h);
}
static void mouse_button_callback(GLFWwindow* window, int button, int action, int mods) {
    // 先给 ImGui，再给应用（应用内部会查 WantCaptureMouse）
    ImGui_ImplGlfw_MouseButtonCallback(window, button, action, mods);
    if (gApp) gApp->onMouseButton(button, action, mods);
}
static void cursor_pos_callback(GLFWwindow* window, double x, double y) {
    ImGui_ImplGlfw_CursorPosCallback(window, x, y);
    if (gApp) gApp->onCursorPos(x, y);
}
static void scroll_callback(GLFWwindow* window, double xoff, double yoff) {
    ImGui_ImplGlfw_ScrollCallback(window, xoff, yoff);
    if (gApp) gApp->onScroll(xoff, yoff);
}
static void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods) {
    ImGui_ImplGlfw_KeyCallback(window, key, scancode, action, mods);
    if (gApp) gApp->onKey(key, action, mods);
    // Ctrl+Q 退出
    if (key == GLFW_KEY_Q && action == GLFW_PRESS && (mods & GLFW_MOD_CONTROL))
        glfwSetWindowShouldClose(window, 1);
}
static void char_callback(GLFWwindow* window, unsigned int c) {
    ImGui_ImplGlfw_CharCallback(window, c);
}

int main(int argc, char** argv) {
    // 命令行可指定网格；默认 spot.obj（构建后会拷到 exe 旁 assets/）
    std::string objPath = (argc >= 2) ? argv[1] : "assets/spot.obj";

    if (!glfwInit()) {
        std::fprintf(stderr, "glfwInit failed\n");
        return 1;
    }
    // OpenGL 3.3 Core：与 glad / ImGui 后端一致
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(1280, 720, "CgalLab", nullptr, nullptr);
    if (!window) {
        std::fprintf(stderr, "glfwCreateWindow failed\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::fprintf(stderr, "gladLoadGLLoader failed\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }
    glfwSwapInterval(1); // vsync

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    {
        // 中文面板：优先微软雅黑等系统字体
        ImGuiIO& io = ImGui::GetIO();
        ImFontConfig cfg;
        cfg.OversampleH = 2;
        cfg.OversampleV = 1;
        cfg.PixelSnapH = true;
        cfg.FontNo = 0; // ttc 集合取第 0 面
        const char* candidates[] = {
            "C:\\Windows\\Fonts\\msyh.ttc",
            "C:\\Windows\\Fonts\\msyhbd.ttc",
            "C:\\Windows\\Fonts\\simhei.ttf",
            "C:\\Windows\\Fonts\\simsun.ttc",
        };
        bool fontOk = false;
        for (const char* path : candidates) {
            if (io.Fonts->AddFontFromFileTTF(path, 18.0f, &cfg, io.Fonts->GetGlyphRangesChineseFull())) {
                fontOk = true;
                break;
            }
        }
        if (!fontOk) io.Fonts->AddFontDefault();
    }
    // false：不让 ImGui 独占安装回调，我们自己链式转发
    ImGui_ImplGlfw_InitForOpenGL(window, false);
    ImGui_ImplOpenGL3_Init("#version 330");

    Application app;
    gApp = &app;
    std::string err;
    if (!app.init(window, objPath, err)) {
        std::fprintf(stderr, "App init failed: %s\n", err.c_str());
        return 1;
    }

    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSetMouseButtonCallback(window, mouse_button_callback);
    glfwSetCursorPosCallback(window, cursor_pos_callback);
    glfwSetScrollCallback(window, scroll_callback);
    glfwSetKeyCallback(window, key_callback);
    glfwSetCharCallback(window, char_callback);

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        app.frame();
        glfwSwapBuffers(window);
    }

    app.shutdown();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    gApp = nullptr;
    return 0;
}
