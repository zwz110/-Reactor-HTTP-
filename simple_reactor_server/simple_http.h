/*
POST /passport/web/login HTTP/1.1\r\n
Host: kyfw.12306.cn\r\n
Connection: keep-alive\r\n
Content-Length: 55\r\n
Accept: application/json, text/javascript, /*; q=0.01\r\n
Origin: https://kyfw.12306.cn\r\n
X-Requested-With: XMLHttpRequest\r\n
User-Agent: Mozilla/5.0 (Windows NT 6.1; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/65.0.3325.146 Safari/537.36\r\n
Content-Type: application/x-www-form-urlencoded; charset=UTF-8\r\n
Referer: https://kyfw.12306.cn/otn/login/init\r\n
Accept-Encoding: gzip, deflate, br\r\n
Accept-Language: zh-CN,zh;q=0.9,en;q=0.8\r\n
Cookie: _passport_session=0b2cc5b86eb74bcc976bfa9dfef3e8a20712; _passport_ct=18d19b0930954d76b8057c732ce4cdcat8137; route=6f50b51faa11b987e576cdb301e545c4; RAIL_EXPIRATION=1526718782244; RAIL_DEVICEID=QuRAhOyIWv9lwWEhkq03x5Yl_livKZxx7gW6_-52oTZQda1c4zmVWxdw5Zk79xSDFHe9LJ57F8luYOFp_yahxDXQAOmEV8U1VgXavacuM2UPCFy3knfn42yTsJM3EYOy-hwpsP-jTb2OXevJj5acf40XsvsPDcM7; BIGipServerpool_passport=300745226.50215.0000; BIGipServerotn=1257243146.38945.0000; BIGipServerpassport=1005060362.50215.0000\r\n
\r\n
username=balloonwj%40qq.com&password=iloveyou&appid=otn
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define req_url_len 2048
#define req_ver_len 64
// HTTP 请求方法枚举
typedef enum {
    HTTP_METHOD_GET,
    HTTP_METHOD_POST,
    HTTP_METHOD_PUT,
    HTTP_METHOD_DELETE,
    HTTP_METHOD_UNKNOWN
} HttpMethod;

// HTTP 请求结构体（存储解析后的关键信息）
typedef struct {
    HttpMethod method;       // 请求方法（GET/POST 等）
    char url[req_url_len];          // 请求 URL（如 /index.html）
    char version[req_ver_len];        // HTTP 版本（如 HTTP/1.1）
    // 头部字段（简化版，只存常用的）
    char host[128];          // Host 头部
    int content_length;      // Content-Length 头部（无则为 0）
    char content_type[128];  // Content-Type 头部
    char body[4096];         // 请求正文（POST/PUT）
    int body_len;            // 正文长度
} HttpRequest;

// 初始化 HTTP 请求结构体
void http_request_init(HttpRequest *req) {
    memset(req, 0, sizeof(HttpRequest));
    req->content_length = 0;
    req->body_len = 0;
    req->method = HTTP_METHOD_UNKNOWN;
}
// 辅助函数：跳过空白字符（空格/Tab）
static char* skip_whitespace(char *p) {
    while (*p && isspace((unsigned char)*p)) //isspace 是 C/C++ 标准库中用于判断一个字符是否为「空白字符」 的函数,非 0（真）：字符是空白字符
    /*
    C 语言中，参数传递默认是「值传递」 —— 调用函数时，会把原始指针的「值（即内存地址）」复制一份，
    传给函数内的局部变量 p。两者指向同一个内存地址，但本身是两个独立的变量
    */ 
        p++;                                //unsigned char是「1 字节无符号整数」，存字符只是其中一个用途，核心是处理字节 / 数值
    return p;
}
static char*skip_no_whitespace(char*p){
    while(*p && !isspace((unsigned char)*p))
        p++;
    return p;
}
// 步骤1：解析请求行（GET /index.html HTTP/1.1）
static int parse_request_line(char *buf, int buf_len, HttpRequest *req) {
    if(buf==nullptr || buf_len<=0 || req==nullptr){
        perror("请求行参数非法!");
        return -1;
    }
    char *p = buf;
    char *end = buf + buf_len;

    // 1. 提取请求方法
    p=skip_whitespace(p);//跳过开头可能的空白字符
    char *method_end = skip_no_whitespace(p);
    if (method_end >= end) return -1; // 不完整
    int method_len = method_end - p;
    char method[16] = {0};
    strncpy(method, p, method_len);//指定长度拷贝字符串的函数（定义在 <string.h> 头文件），核心解决了 strcpy 无长度限制导致的「缓冲区溢出」问题
    
    // 转换为枚举
    if (strcasecmp(method, "GET") == 0) {
        req->method = HTTP_METHOD_GET;
    } else if (strcasecmp(method, "POST") == 0) {
        req->method = HTTP_METHOD_POST;
    } else if (strcasecmp(method, "PUT") == 0) {
        req->method = HTTP_METHOD_PUT;
    } else if (strcasecmp(method, "DELETE") == 0) {
        req->method = HTTP_METHOD_DELETE;
    } else {
        req->method = HTTP_METHOD_UNKNOWN;
        return -2; // 不支持的方法
    }

    // 2. 提取 URL
    p = skip_whitespace(method_end);
    char *url_end = skip_no_whitespace(p);
    if (url_end >= end) return -1;// 不完整
    int url_len = url_end - p;
    /*
    C 语言中，字符串的本质是「以 \0（空字符）结尾的字符数组」：
    如果没有 \0，printf/strlen/strcmp 等字符串函数会「越界读取」
    req_url_len-1为\0预留空间。
    */
    ssize_t u_len=url_len < req_url_len-1 ? url_len : req_url_len-1;
    strncpy(req->url, p, u_len);
    req->url[u_len]='\0';

    // 3. 提取 HTTP 版本
    p = skip_whitespace(url_end);
    char *version_end = p;
    while (version_end < end && *version_end != '\r' && *version_end != '\n') version_end++;
    if (version_end >= end) return -1;//不完整
    int version_len = version_end - p;
    ssize_t v_len=version_len < (req_ver_len-1) ? version_len : req_ver_len-1;
    strncpy(req->version, p, v_len);
    req->version[v_len]='\0';

    // 跳过请求行的 \r\n
    return version_end - buf + 2; // 返回请求行的总长度（含 \r\n）
}

// 步骤2：解析请求头部（直到 \r\n\r\n）
static int parse_headers(char *buf, int buf_len, HttpRequest *req) {
    char *p = buf;
    char *end = buf + buf_len;
    int header_len = 0;

    while (p < end) {
        // 找行结束符 \r\n
        char *line_end = strstr(p, "\r\n");//strstr()是在一个字符串中查找另一个字符串首次出现位置的函数
        if (!line_end) break; // 头部不完整
        int line_len = line_end - p;
        header_len += line_len + 2; // 累计头部长度（含 \r\n）

        // 空行：头部结束
        if (line_len == 0) {
            return header_len + 2; // 返回头部总长度（含最后的 \r\n\r\n），+2 是因为当前 line_len 没算最后的 \r\n
        }

        // 解析单个头部字段（如 Host: 127.0.0.1:8080）
        char *colon = strchr(p, ':');//strchar()在字符串中查找单个字符首次出现位置
        if (!colon || colon==p || colon >= line_end) {
            // 跳过当前行：先找到行尾的 \n，p 指向 \n 的下一个字符
            p=line_end+2;
            continue;
        }

        // 提取头部名和值
        int key_len = colon - p;
        char key[64] = {0};
        strncpy(key, p, key_len);
        char *value = skip_whitespace(colon + 1);
        int value_len = line_end - value;
        char value_buf[256] = {0};
        ssize_t v_len=value_len < sizeof(value_buf)-1 ? value_len : sizeof(value_buf)-1;
        strncpy(value_buf, value, v_len);


        // 保存常用头部
        if (strcasecmp(key, "Host") == 0) {//strcasecmp()用于忽略大小写比较两个字符串
            strncpy(req->host, value_buf, sizeof(req->host)-1);
        } else if (strcasecmp(key, "Content-Length") == 0) {
            req->content_length = atoi(value_buf);
        } else if (strcasecmp(key, "Content-Type") == 0) {
            strncpy(req->content_type, value_buf, sizeof(req->content_type)-1);
        }

        // 处理下一个头部
        p = line_end + 2;
    }

    return -1; // 头部不完整（未找到 \r\n\r\n）
}

// 步骤3：解析完整的 HTTP 请求（整合所有步骤）
// 返回值：>0 成功（返回已解析的字节数）；-1 数据不完整；-2 解析失败
int http_parse_request(char *buf, int buf_len, HttpRequest *req) {
    http_request_init(req);
    if (buf_len < 4) return -1; // 至少需要 "GET " 长度

    // 1. 解析请求行
    int req_line_len = parse_request_line(buf, buf_len, req);
    if (req_line_len <= 0) return req_line_len; // -1 不完整，-2 方法不支持

    // 2. 解析请求头部（从请求行结束后开始）
    char *header_buf = buf + req_line_len;
    int header_buf_len = buf_len - req_line_len;
    int header_len = parse_headers(header_buf, header_buf_len, req);
    if (header_len <= 0) return header_len; // -1 头部不完整

    // 3. 解析请求正文（POST/PUT 才有）
    int total_header_len = req_line_len + header_len;
    if (req->content_length > 0 && (req->method == HTTP_METHOD_POST || req->method == HTTP_METHOD_PUT)) {
        int body_avail = buf_len - total_header_len;
        if (body_avail < req->content_length) {
            return -1; 
        }
        // 拷贝正文
        req->body_len = req->content_length;
        strncpy(req->body, buf + total_header_len, req->content_length < sizeof(req->body)-1 ? req->content_length : sizeof(req->body)-1);
    }

    // 返回已解析的总字节数
    return total_header_len + req->body_len;
}

// 构造 HTTP 响应（简化版，支持 200/404/405）
// 返回值：响应字节数
int http_build_response(HttpRequest *req, char *resp_buf, int resp_buf_len) {
    // 1. 基础响应头部
    const char *status_line = "HTTP/1.1 200 OK\r\n";
    const char *content_type = "Content-Type: text/html; charset=utf-8\r\n";
    const char *server_header = "Server: MyHTTPServer/1.0\r\n";
    
    // 2. 响应正文（根据 URL 模拟路由）
    char body[4096] = {0};
    if (req->method == HTTP_METHOD_UNKNOWN) {
        status_line = "HTTP/1.1 405 Method Not Allowed\r\n";
        snprintf(body, sizeof(body), "<h1>405 Method Not Allowed</h1>");
    } 
    /*
    按「逐字符 ASCII 码差值」返回，规则清晰且固定：
    - 0：str1 和 str2 完全相等；
    - 负数：str1 小于 str2（第一个不同字符的 ASCII 码差值为负）；
    - 正数：str1 大于 str2（第一个不同字符的 ASCII 码差值为正）。
    */
    else if (strcmp(req->url, "/") == 0 || strcmp(req->url, "/index.html") == 0) {
        snprintf(body, sizeof(body), 
                 "<h1>Hello HTTP!</h1>"
                 "<p>Method: %s</p>"
                 "<p>URL: %s</p>"
                 "<p>Host: %s</p>",
                 req->method == HTTP_METHOD_GET ? "GET" : "POST",
                 req->url, req->host);
        if (req->body_len > 0) {
            snprintf(body + strlen(body), sizeof(body) - strlen(body),
                     "<p>POST Body: %s</p>", req->body);
        }
    } else {
        status_line = "HTTP/1.1 404 Not Found\r\n";
        snprintf(body, sizeof(body), "<h1>404 Not Found</h1><p>URL: %s</p>", req->url);
    }

    // 3. 拼接响应
    int len = 0;
    len += snprintf(resp_buf + len, resp_buf_len - len, "%s", status_line);
    len += snprintf(resp_buf + len, resp_buf_len - len, "%s", content_type);
    len += snprintf(resp_buf + len, resp_buf_len - len, "%s", server_header);
    len += snprintf(resp_buf + len, resp_buf_len - len, "Content-Length: %zu\r\n", strlen(body));
    len += snprintf(resp_buf + len, resp_buf_len - len, "\r\n"); // 空行
    len += snprintf(resp_buf + len, resp_buf_len - len, "%s", body);

    return len;
}