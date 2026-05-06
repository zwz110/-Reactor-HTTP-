# Reactor HTTP Server

[English](#english) | [中文](#chinese)

<h2 id="chinese">中文</h2>

## 📖 项目介绍

**Reactor HTTP Server** 是一个高性能的 HTTP 服务器框架，使用 C++ 和 C 构建。该项目采用 Reactor 设计模式，提供高效的网络 I/O 处理和事件驱动架构。

### ✨ 主要特性

- **高性能事件驱动架构** - 基于 Reactor 模式设计，支持高并发连接
- **C/C++ 实现** - 核心逻辑采用 C++ 编写，C 语言用于底层系统接口
- **非阻塞 I/O** - 完全非阻塞的网络操作，最大化系统吞吐量
- **多协议支持** - 支持标准 HTTP 协议的请求处理
- **易于集成** - 提供清晰的 API 接口，方便集成到其他项目中
- **可扩展性** - 模块化设计，易于扩展和定制

### 🏗️ 项目结构

```
-Reactor-HTTP-/
├── src/                    # 源代码目录
│   ├── reactor/           # Reactor 模式实现
│   ├── http/              # HTTP 协议处理
│   └── network/           # 网络层代码
├── include/               # 头文件目录
├── test/                  # 测试代码
├── docs/                  # 文档
├── CMakeLists.txt         # CMake 构建配置
└── README.md              # 本文件
```

### 🚀 快速开始

#### 编译要求

- C++11 或更高版本
- CMake 3.10 或更高版本
- Linux/Unix 系统（推荐）

#### 编译步骤

```bash
# 克隆项目
git clone https://github.com/zwz110/-Reactor-HTTP-.git
cd -Reactor-HTTP-

# 创建构建目录
mkdir build && cd build

# 编译
cmake ..
make

# 运行测试（如果有）
make test
```

### 📝 使用示例

```cpp
#include "reactor_http_server.h"

int main() {
    // 创建服务器实例
    ReactorHTTPServer server(8080);
    
    // 注册请求处理器
    server.registerHandler("/", [](const Request& req, Response& res) {
        res.setStatus(200);
        res.setBody("Hello, World!");
    });
    
    // 启动服务器
    server.start();
    
    return 0;
}
```

### 🏃 性能特点

- **低延迟** - 事件驱动架构确保快速响应
- **高吞吐量** - 支持数千并发连接
- **内存高效** - 优化的内存管理和资源使用
- **CPU 友好** - 高效的事件循环实现

### 📚 文档

详细的 API 文档和使用指南请参考 `docs/` 目录。

### 🤝 贡献

欢迎提交 Issues 和 Pull Requests！

### 📄 许可证

请参考项目中的 LICENSE 文件（如果存在）。

---

<h2 id="english">English</h2>

## 📖 Introduction

**Reactor HTTP Server** is a high-performance HTTP server framework built with C++ and C. The project adopts the Reactor design pattern, providing efficient network I/O handling and event-driven architecture.

### ✨ Key Features

- **High-Performance Event-Driven Architecture** - Designed with Reactor pattern supporting high concurrent connections
- **C/C++ Implementation** - Core logic in C++, C language for low-level system interfaces
- **Non-blocking I/O** - Fully non-blocking network operations to maximize system throughput
- **Multi-Protocol Support** - Support for standard HTTP protocol request handling
- **Easy Integration** - Clean API interfaces for seamless integration into other projects
- **Extensibility** - Modular design for easy extension and customization

### 🏗️ Project Structure

```
-Reactor-HTTP-/
├── src/                    # Source code directory
│   ├── reactor/           # Reactor pattern implementation
│   ├── http/              # HTTP protocol handling
│   └── network/           # Network layer code
├── include/               # Header files
├── test/                  # Test code
├── docs/                  # Documentation
├── CMakeLists.txt         # CMake build configuration
└── README.md              # This file
```

### 🚀 Quick Start

#### Requirements

- C++11 or higher
- CMake 3.10 or higher
- Linux/Unix system (recommended)

#### Build Instructions

```bash
# Clone the repository
git clone https://github.com/zwz110/-Reactor-HTTP-.git
cd -Reactor-HTTP-

# Create build directory
mkdir build && cd build

# Build
cmake ..
make

# Run tests (if available)
make test
```

### 📝 Usage Example

```cpp
#include "reactor_http_server.h"

int main() {
    // Create server instance
    ReactorHTTPServer server(8080);
    
    // Register request handler
    server.registerHandler("/", [](const Request& req, Response& res) {
        res.setStatus(200);
        res.setBody("Hello, World!");
    });
    
    // Start server
    server.start();
    
    return 0;
}
```

### 🏃 Performance Highlights

- **Low Latency** - Event-driven architecture ensures fast response
- **High Throughput** - Support for thousands of concurrent connections
- **Memory Efficient** - Optimized memory management and resource usage
- **CPU Friendly** - Efficient event loop implementation

### 📚 Documentation

For detailed API documentation and usage guides, please refer to the `docs/` directory.

### 🤝 Contributing

Issues and Pull Requests are welcome!

### 📄 License

Please refer to the LICENSE file in the project (if available).

---

**Language Composition:**
- C++: 56.3%
- C: 36%
- JavaScript: 3.9%
- Shell: 3.8%
