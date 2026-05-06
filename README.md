# Simple Reactor HTTP Server

基于 Reactor 模式的高性能 HTTP 服务器，采用 C/C++ 实现，支持多进程 + 多线程架构，使用 epoll 边缘触发模式进行 I/O 多路复用。

## 项目概述

本项目是一个轻量级但功能完整的 HTTP 服务器实现，核心目标是：

- 演示 Reactor 设计模式在网络编程中的应用
- 实现基于 epoll 边缘触发（ET）模式的高并发 I/O 处理
- 支持多进程架构，充分利用多核 CPU 资源
- 提供完整的 HTTP/1.1 请求解析与响应构建能力
- 适用于学习网络编程、epoll 机制、Reactor 模式的参考项目

## 技术架构

### 整体架构

```
┌─────────────────────────────────────────────────────────────┐
│                        父进程                                │
│                   (等待子进程退出)                            │
└──────────────────────────┬──────────────────────────────────┘
                           │ fork()
          ┌────────────────┼────────────────┐
          ▼                ▼                ▼
    ┌───────────┐    ┌───────────┐    ┌───────────┐
    │  子进程 1  │    │  子进程 2  │    │  子进程 N  │  (默认 16 个)
    │           │    │           │    │           │
    │ ┌───────┐ │    │ ┌───────┐ │    │ ┌───────┐ │
    │ │Acceptor│ │    │ │Acceptor│ │    │ │Acceptor│ │
    │ │ Thread │ │    │ │ Thread │ │    │ │ Thread │ │
    │ └───┬───┘ │    │ └───┬───┘ │    │ └───┬───┘ │
    │     │     │    │     │     │    │     │     │
    │  ┌──┴──┐  │    │  ┌──┴──┐  │    │  ┌──┴──┐  │
    │  │IO线程│  │    │  │IO线程│  │    │  │IO线程│  │ (默认 16 个/进程)
    │  │池   │  │    │  │池   │  │    │  │池   │  │
    │  └─────┘  │    │  └─────┘  │    │  └─────┘  │
    └───────────┘    └───────────┘    └───────────┘
              \         │         /
               \        │        /
                ┌───────┴───────┐
                │  g_listenfd   │ (SO_REUSEPORT 共享监听)
                └───────────────┘
```

### 核心技术栈

| 技术 | 说明 |
|------|------|
| epoll (ET 模式) | Linux 高性能 I/O 多路复用，边缘触发模式减少事件触发次数 |
| Reactor 模式 | 事件驱动架构，分离 I/O 多路复用与事件处理 |
| 多进程 | 利用 SO_REUSEPORT 实现多进程共享监听端口 |
| 多线程 | 每个子进程内部使用线程池处理连接事件 |
| 非阻塞 I/O | 所有 socket 设置为非阻塞模式，避免阻塞等待 |
| 互斥锁 | 保护共享连接表，确保线程安全 |

## 文件结构

```
simple_reactor_server/
├── simple_http.h    # HTTP 协议解析与响应构建模块
├── main1.h          # Reactor 核心、连接管理、线程池实现
├── main.cpp         # 程序入口、多进程管理
└── README.md        # 项目文档
```

### 各文件作用

#### `simple_http.h` - HTTP 协议处理模块

负责 HTTP 请求的解析和响应的构建，包含：

- **数据结构定义**：`HttpRequest` 结构体、`HttpMethod` 枚举
- **请求解析**：`http_parse_request()` 解析完整的 HTTP 请求
- **响应构建**：`http_build_response()` 生成 HTTP 响应报文

#### `main1.h` - Reactor 核心模块

实现 Reactor 模式的核心逻辑，包含：

- **连接管理**：`Connection` 结构体、`g_conn_map` 连接表
- **Reactor 线程**：`Reactor` 结构体、`reactor_thread_func()` 线程函数
- **Acceptor 线程**：`accept_thread_func()` 接受新连接
- **事件处理**：`to_recv()` 接收数据、`to_send()` 发送数据
- **epoll 操作**：`epoll_operate()` 封装 epoll_ctl
- **监听服务**：`create_listen_server()` 创建监听 socket

#### `main.cpp` - 程序入口

负责多进程架构的搭建：

- 创建监听服务
- fork 多个子进程（默认 16 个）
- 父进程等待子进程退出
- 子进程创建 IO 线程池和 Acceptor 线程

## 核心模块详细说明

### 1. HTTP 协议模块 (`simple_http.h`)

#### 数据结构

```c
// HTTP 请求方法枚举
typedef enum {
    HTTP_METHOD_GET,
    HTTP_METHOD_POST,
    HTTP_METHOD_PUT,
    HTTP_METHOD_DELETE,
    HTTP_METHOD_UNKNOWN
} HttpMethod;

// HTTP 请求结构体
typedef struct {
    HttpMethod method;        // 请求方法
    char url[2048];           // 请求 URL
    char version[64];         // HTTP 版本
    char host[128];           // Host 头部
    int content_length;       // Content-Length
    char content_type[128];   // Content-Type
    char body[4096];          // 请求正文
    int body_len;             // 正文长度
} HttpRequest;
```

#### 关键函数

##### `http_parse_request()`

解析完整的 HTTP 请求报文。

**参数：**
- `buf`: 原始请求数据缓冲区
- `buf_len`: 缓冲区长度
- `req`: 输出参数，解析后的请求结构体

**返回值：**
- `>0`: 成功解析的字节数
- `-1`: 数据不完整，需要更多数据
- `-2`: 解析失败（不支持的请求方法等）

**解析流程：**
1. 解析请求行（方法、URL、版本）
2. 解析请求头部（Host、Content-Length、Content-Type 等）
3. 解析请求正文（POST/PUT 请求）

##### `http_build_response()`

根据请求构建 HTTP 响应报文。

**参数：**
- `req`: 已解析的请求结构体
- `resp_buf`: 响应缓冲区
- `resp_buf_len`: 响应缓冲区长度

**返回值：** 生成的响应字节数

**路由规则：**
- `/` 或 `/index.html`: 返回 200 OK，显示请求信息
- 其他 URL: 返回 404 Not Found
- 未知方法: 返回 405 Method Not Allowed

### 2. Reactor 核心模块 (`main1.h`)

#### Connection 结构体

表示一个客户端连接：

```cpp
struct Connection {
    int fd;                      // 客户端 socket 文件描述符
    std::string recv_buffer;     // 接收缓冲区
    std::string send_buffer;     // 发送缓冲区
    bool is_closed;              // 连接是否已关闭
    bool want_write;             // 是否需要写事件
    bool want_read;              // 是否需要读事件
    struct sockaddr_in peer_addr;// 客户端地址
    pthread_mutex_t mutex;       // 连接级互斥锁
};
```

#### Reactor 结构体

表示一个 IO 线程：

```cpp
struct Reactor {
    int epollfd;     // epoll 文件描述符
    pthread_t pid;   // 线程 ID
};
```

#### 关键函数

##### `to_recv()` - 数据接收处理

1. 循环接收数据直到 EAGAIN/EWOULDBLOCK
2. 将数据追加到 `recv_buffer`
3. 调用 `http_parse_request()` 解析 HTTP 请求
4. 根据解析结果构建响应并放入 `send_buffer`
5. 注册写事件等待发送

##### `to_send()` - 数据发送处理

1. 从 `send_buffer` 循环发送数据
2. 处理 EAGAIN/EWOULDBLOCK 暂停发送
3. 更新发送缓冲区（移除已发送部分）
4. 数据全部发送完成后注销写事件

##### `reactor_thread_func()` - IO 线程主函数

1. 创建 epoll 实例
2. 循环调用 `epoll_wait()` 等待事件
3. 根据事件类型调用 `to_recv()` 或 `to_send()`
4. 处理错误和连接关闭事件

##### `accept_thread_func()` - Acceptor 线程主函数

1. 将监听 socket 注册到 epoll
2. 循环调用 `epoll_wait()` 等待新连接
3. 批量接受连接（ET 模式要求循环到 EAGAIN）
4. 设置非阻塞模式
5. 将新连接分配到 IO 线程（轮询分配）

### 3. 程序入口 (`main.cpp`)

#### 多进程架构

```cpp
int process_num = 16;  // 默认 16 个子进程

for (int i = 0; i < process_num; ++i) {
    pid_t pid = fork();
    if (pid == 0) {
        // 子进程：创建线程池
        break;
    }
}

if (getpid() == parent_pid) {
    // 父进程：等待所有子进程
    for (int i = 0; i < process_num; ++i) {
        wait(&status);
    }
} else {
    // 子进程：创建 IO 线程池 + Acceptor 线程
}
```

## API 接口规范

### 支持的 HTTP 方法

| 方法 | 说明 | 支持状态 |
|------|------|----------|
| GET | 获取资源 | 支持 |
| POST | 提交数据 | 支持 |
| PUT | 更新资源 | 支持（解析） |
| DELETE | 删除资源 | 支持（解析） |

### 路由接口

| URL | 方法 | 响应码 | 说明 |
|-----|------|--------|------|
| `/` | GET/POST | 200 | 首页，显示请求信息 |
| `/index.html` | GET/POST | 200 | 同首页 |
| 其他 | 任意 | 404 | 资源未找到 |

### 响应格式

```
HTTP/1.1 200 OK
Content-Type: text/html; charset=utf-8
Server: MyHTTPServer/1.0
Content-Length: <length>

<html body>
```

## 编译与运行指南

### 环境要求

- **操作系统**: Linux（需要 epoll 支持）
- **编译器**: GCC 或 Clang（支持 C++11 及以上）
- **依赖库**: pthread、microhttpd（头文件引用但未实际使用）

### 编译命令

```bash
g++ -std=c++11 -o server main.cpp -lpthread
```

或使用优化编译：

```bash
g++ -std=c++11 -O2 -o server main.cpp -lpthread
```

### 运行方式

```bash
./server <port>
```

**示例：**

```bash
./server 8080
```

### 测试方法

#### 使用 curl 测试

```bash
# GET 请求
curl http://127.0.0.1:8080/

# POST 请求
curl -X POST -d "username=test&password=123" http://127.0.0.1:8080/

# 404 测试
curl http://127.0.0.1:8080/notfound
```

#### 使用浏览器

访问 `http://127.0.0.1:8080/` 或 `http://127.0.0.1:8080/index.html`

## 配置参数

在 `main1.h` 中可调整以下参数：

| 参数 | 默认值 | 说明 |
|------|--------|------|
| `IO_thread_num` | 16 | 每个子进程的 IO 线程数 |
| `max_events` | 6144 | epoll 最大事件数 |

在 `main.cpp` 中可调整：

| 参数 | 默认值 | 说明 |
|------|--------|------|
| `process_num` | 16 | 子进程数量 |

## 常见问题解决方案

### 1. 编译错误：找不到头文件

**问题：** `fatal error: sys/epoll.h: No such file or directory`

**原因：** epoll 是 Linux 特有 API，不支持 Windows/macOS。

**解决方案：** 在 Linux 环境下编译运行，或使用 WSL（Windows Subsystem for Linux）。

### 2. 绑定端口失败

**问题：** `bind() error!: Address already in use`

**原因：** 端口处于 TIME_WAIT 状态。

**解决方案：** 
- 代码已设置 `SO_REUSEADDR` 和 `SO_REUSEPORT`，通常可自动解决
- 或等待一段时间后重试
- 或使用 `lsof -i :<port>` 查看占用端口的进程

### 3. 连接无法建立

**问题：** 客户端连接超时

**排查步骤：**
1. 检查防火墙是否放行端口
2. 使用 `netstat -tlnp | grep <port>` 确认监听状态
3. 检查子进程是否正常创建（`ps aux | grep server`）

### 4. 高并发下性能问题

**优化建议：**
- 增加 `IO_thread_num` 和 `process_num`
- 增大 `max_events` 值
- 调整系统 epoll 限制：`echo 65535 > /proc/sys/fs/epoll/max_user_watches`

### 5. 内存泄漏

**注意：** 当前实现在连接关闭时调用 `delete conn` 释放内存，但异常情况下可能存在泄漏风险。建议使用智能指针或内存池管理。

## 注意事项

### 平台限制

- **仅支持 Linux**：依赖 epoll API，不支持 Windows/macOS 原生环境
- 需要 root 权限或使用 1024 以上端口号

### 并发模型

- 采用 **多进程 + 多线程** 混合模型
- 每个子进程独立维护连接表，进程间不共享连接
- SO_REUSEPORT 由内核负责连接分配到不同进程

### 线程安全

- `g_conn_map` 使用全局互斥锁 `g_conn_mutex` 保护
- 每个 `Connection` 对象有独立的 `mutex` 保护
- 注意：当前实现存在潜在的锁粒度问题，高并发下可能成为瓶颈

### HTTP 协议限制

- 仅支持 HTTP/1.1 基础功能
- 不支持 Keep-Alive 长连接（响应后关闭）
- 不支持 Chunked Transfer Encoding
- 不支持 HTTPS/TLS
- 请求体最大 4096 字节

### 已知问题

1. **连接分配策略**：使用 `fd % IO_thread_num` 分配可能导致负载不均
2. **锁竞争**：全局 `g_conn_mutex` 在高并发下可能成为性能瓶颈
3. **资源清理**：异常退出时可能存在文件描述符泄漏
4. **microhttpd 依赖**：`main1.h` 包含了 `<microhttpd.h>` 但未实际使用

## 维护建议

### 代码优化方向

1. **连接分配优化**：使用最小连接数或轮询策略替代 `fd % N`
2. **锁优化**：使用无锁数据结构或细粒度锁减少竞争
3. **内存管理**：使用内存池或智能指针管理连接对象
4. **HTTP 完善**：支持 Keep-Alive、Chunked、Range 等特性
5. **日志系统**：添加结构化日志便于调试和监控

### 性能调优

1. 调整 epoll 事件数与线程数匹配
2. 使用 `SO_REUSEPORT` 时确保内核版本 >= 3.9
3. 考虑使用 `accept4()` 替代 `accept()` 减少系统调用
4. 启用 TCP_NODELAY 减少延迟

### 安全建议

1. 添加请求大小限制防止缓冲区溢出
2. 实现连接超时机制清理僵尸连接
3. 添加请求频率限制防止 DoS 攻击
4. 敏感信息（如密码）不应明文显示在响应中

## 许可证

本项目仅供学习参考使用。
