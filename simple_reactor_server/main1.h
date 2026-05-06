#include<iostream>
#include<sys/socket.h>
#include<netinet/in.h>
#include "simple_http.h"
#include<unistd.h>
#include<sys/epoll.h>
#include<fcntl.h>
#include<pthread.h>
#include<time.h>
#include<unordered_map>
#include<thread>
#include<arpa/inet.h>
#include<microhttpd.h>
#include<cstring>
#include<vector>


const int IO_thread_num=16;    // IO 线程数
int max_events=6144;    // epoll 最大事件数
int g_listenfd=-2;
struct Connection{
    int fd;
    std::string recv_buffer;
    std::string send_buffer;
    bool is_closed=false;
    bool want_write=false;
    bool want_read=true;
    struct sockaddr_in peer_addr;
    pthread_mutex_t mutex;
    
    Connection():peer_addr{},mutex(PTHREAD_MUTEX_INITIALIZER){}
};
pthread_mutex_t g_conn_mutex=PTHREAD_MUTEX_INITIALIZER;//互斥访问全局连接表;
std::unordered_map<int,Connection*>g_conn_map;


void release_client(Connection*conn){
    if(!conn||conn->is_closed)   return ;
    int fd=conn->fd;
    
    conn->is_closed=true;
    

    close(conn->fd);
    delete conn;//释放内存
    // std::cout << "Connection closed, fd: " << fd << std::endl;
}

//2. Reactor 核心（IO 线程封装）

struct Reactor{
    int epollfd=-1; //当前 IO 线程的 epoll fd
    pthread_t pid;  //线程 ID
};
Reactor g_reactors[IO_thread_num];  // IO 线程数组

int set_non_blocking(int fd){
    // 步骤1：获取当前标志（F_GETFL）
    int flags=fcntl(fd,F_GETFL,0);
    if(flags==-1){
        perror("fcntl F_GETFL failed!");
        return  -1;
    }
    // 步骤2：添加 O_NONBLOCK 标志（按位或）
    // 注意：不要直接赋值！否则会覆盖原有标志（比如O_RDWR）
    if(fcntl(fd,F_SETFL,flags | O_NONBLOCK)==-1){
        perror("fcntl F_SETFL failed!");
        return -1;
    }
    return 0;
}

// 向 epoll 注册/修改/删除事件
int epoll_operate(int epollfd,int op,int fd,uint32_t events){
    struct epoll_event ev;
    ev.data.fd=fd;
    ev.events=events;
    return epoll_ctl(epollfd,op,fd,&ev);
}

void to_recv(Connection*conn){
    // std::cout << "[to_recv 入口] fd=" << conn->fd << std::endl;
    // std::cout << "[to_recv 尝试获取 conn->mutex] fd=" << conn->fd << std::endl;
    pthread_mutex_lock(&conn->mutex);
    // std::cout << "[to_recv 已经获取 conn->mutex] fd=" << conn->fd << std::endl;
    if(conn->is_closed){
        pthread_mutex_unlock(&conn->mutex);
        // std::cout << "to_recv: conn 已关闭，fd=" << conn->fd << std::endl;  // 添加日志
        // std::cout << "[to_recv 释放 conn->mutex] fd=" << conn->fd << std::endl;
        pthread_mutex_unlock(&conn->mutex);
        return ;
    }
    char tem_buf[4096]={0};
    bool is_error=false;
    bool is_closed=false;
    
    ssize_t  n;
    ssize_t total_read=0;
    while(true){
        n=recv(conn->fd,tem_buf,sizeof(tem_buf),0);
        if(n==0){
            // std::cout << "客户端断开连接! fd: " << conn->fd << std::endl;
            is_closed=true;
            break;
        }
        else if(n==-1){
            if(errno==EINTR)
                continue;
            if(errno==EWOULDBLOCK || errno==EAGAIN)//数据接收完
                // std::cout << "to_recv: 数据接收完 (EAGAIN), total_read=" << total_read << ", errno=" << errno << std::endl;  
                break;
            perror("recv() error!");
            is_error=true;
            break;
        }
        else{
            conn->recv_buffer.append(tem_buf,n);
            total_read+=n;
        }
    }
    if(is_closed || is_error){
        // std::cout << "to_recv: is_closed=" << is_closed << ", is_error=" << is_error << std::endl;  
        pthread_mutex_lock(&g_conn_mutex);
        g_conn_map.erase(conn->fd);
        release_client(conn);
        pthread_mutex_unlock(&g_conn_mutex);
        // std::cout << "[to_recv 释放 conn->mutex] fd=" << conn->fd << std::endl;
        pthread_mutex_unlock(&conn->mutex);
        return ;
    }  
    // std::cout<<"接收到："<<conn->recv_buffer<<std::endl;
    // std::cout<<"recv_buffer 长度："<<conn->recv_buffer.length()<<std::endl;
    HttpRequest req;
    http_request_init(&req);
    std::vector<char>buf(conn->recv_buffer.length()+1);
    std::memcpy(buf.data(),conn->recv_buffer.c_str(),conn->recv_buffer.length());
    buf[conn->recv_buffer.length()]='\0';  // 添加字符串结束符
    int h_req=http_parse_request(buf.data(),conn->recv_buffer.length(),&req);
    // std::cout<<"http_parse_request 返回："<<h_req<<std::endl;
    
    if(h_req==-1) {
        // 数据不完整，保留数据等待下次接收
        // std::cout<<"数据不完整，等待更多数据..."<<std::endl;
        pthread_mutex_unlock(&conn->mutex);
        return;
    }
    else if(h_req==-2) {
        char resp_buf[1024]={0};
        req.method=HTTP_METHOD_UNKNOWN;
        int resp_len=http_build_response(&req,resp_buf,sizeof(resp_buf));
        conn->send_buffer.assign(resp_buf);
        conn->recv_buffer.clear();
        pthread_mutex_unlock(&conn->mutex);
        if(!conn->want_write){
            conn->want_write=true;
            epoll_operate(g_reactors[conn->fd % IO_thread_num].epollfd,EPOLL_CTL_MOD,conn->fd,EPOLLOUT | EPOLLIN | EPOLLET);
        }
    }
    else {
        // 成功解析，构建响应
        // std::cout<<"成功解析！解析了 "<<h_req<<" 字节"<<std::endl;
        // std::cout<<"请求方法："<<req.method<<", URL: "<<req.url<<std::endl;
        char resp_buf[8192]={0};
        int response_len=http_build_response(&req,resp_buf,sizeof(resp_buf));
        conn->send_buffer.assign(resp_buf);
        // 移除已解析的数据
        conn->recv_buffer.erase(0, h_req);
        pthread_mutex_unlock(&conn->mutex);
        // 触发写事件（发送响应）
        if(!conn->want_write){
            conn->want_write=true;
            epoll_operate(g_reactors[conn->fd % IO_thread_num].epollfd,EPOLL_CTL_MOD,conn->fd,EPOLLOUT | EPOLLIN | EPOLLET);
        }
    }
}
void to_send(Connection*conn){
    // std::cout << "[to_send 入口] fd=" << conn->fd << std::endl;
    // std::cout << "[to_send 尝试获取 conn->mutex] fd=" << conn->fd << std::endl;
    pthread_mutex_lock(&conn->mutex);
    // std::cout << "[to_send 已经获取 conn->mutex] fd=" << conn->fd << std::endl;
    if(conn->is_closed){
        pthread_mutex_unlock(&conn->mutex);
        return ;
    }
    if(conn->send_buffer.empty()){
        if(conn->want_write){
            conn->want_write=false;
            epoll_operate(g_reactors[conn->fd % IO_thread_num].epollfd,EPOLL_CTL_MOD,conn->fd,EPOLLIN | EPOLLET);
        }
        pthread_mutex_unlock(&conn->mutex);
        return ;
    }
    bool is_error=false;
    char*data=conn->send_buffer.data();
    char*ptr=data;
    ssize_t total_send=0;
    int len=conn->send_buffer.size();
    while(len>0){
        ssize_t n=send(conn->fd,ptr,len,0);
        if(n<0){
            if(errno==EINTR)    continue;   // 被信号中断，继续发
            else if(errno==EAGAIN | errno==EWOULDBLOCK)  break;  // 内核发送缓冲区满，暂停发送（等待下一次写事件）
            else{
                perror("send() error!");
                is_error=true;
                break;
            }
        }
        else{
            len-=n;
            ptr+=n;
            total_send+=n;
        }
    }
    // 处理异常
    if(is_error){
        pthread_mutex_unlock(&conn->mutex);
        pthread_mutex_lock(&g_conn_mutex);
        g_conn_map.erase(conn->fd);
        release_client(conn);
        pthread_mutex_unlock(&g_conn_mutex);
        
        return ;
    }
    // 更新发送缓冲区：移除已发送的部分
    if(total_send>0){
        conn->send_buffer.erase(0,total_send);
        // std::cout << "Sent data, fd: " << conn->fd << ", sent len: " << total_send << std::endl;
    }
    // 如果数据全部发完，注销写事件
    if(conn->send_buffer.empty()){
        conn->want_write=false;
        epoll_operate(g_reactors[conn->fd % IO_thread_num].epollfd,EPOLL_CTL_MOD,conn->fd,EPOLLIN | EPOLLET);
    }
    pthread_mutex_unlock(&conn->mutex);
    // std::cout << "[to_send 释放 conn->mutex] fd=" << conn->fd << std::endl;
}


void* reactor_thread_func(void*args){
    // std::cout<<"监听套接字已创建，g_listenfd="<<g_listenfd<<std::endl;
    Reactor*reactor=(Reactor*)args;
    struct epoll_event ev[max_events];
    // 创建 epoll 句柄。
    reactor->epollfd=epoll_create(1);
    if(reactor->epollfd==-1){
        perror("epoll_create() error!");
        close(reactor->epollfd);
        pthread_exit(nullptr);
    }
    // std::cout << "IO thread start, tid: " << pthread_self() << std::endl;
    while(true){
        // 等待监视的 socket 有事件发生。
        int infds=epoll_wait(reactor->epollfd,ev,max_events,-1);
        // std::cout << "[线程" << pthread_self() << "] epoll_wait 返回 infds=" << infds << std::endl;  // 添加日志
        if(infds==-1){
            if(errno==EINTR) continue;
            perror("epoll_wait() error!");
            pthread_mutex_lock(&g_conn_mutex);
            for(auto p=g_conn_map.begin();p!=g_conn_map.end();){
                if(g_reactors[p->first%IO_thread_num].epollfd==reactor->epollfd){
                    epoll_operate(reactor->epollfd,EPOLL_CTL_DEL,p->first,0);
                    release_client(p->second);
                    p=g_conn_map.erase(p);//删除当前迭代器指向的元素
                                          //返回一个 指向下一个有效元素的迭代器
                }
                else{
                    ++p;
                }
            }
            pthread_mutex_unlock(&g_conn_mutex);
            if(reactor->epollfd!=-1){
            close(reactor->epollfd);
            reactor->epollfd=-1;
            }
            break;
        }
        else if(infds==0){
            // std::cout<<"超时，正在重试...\n";
            continue;
        }
        else{
            // std::cout << "[线程" << pthread_self() << "] 开始处理 " << infds << " 个事件" << std::endl;  // 添加日志
            for(int i=0;i<infds;++i){
                int fd=ev[i].data.fd;
                uint32_t events=ev[i].events;
                // reactor_thread_func 中
                // std::cout << "epoll_wait 返回，fd=" << fd << ", events=" << events 
                // << " (EPOLLIN=" << (events&EPOLLIN) << ", EPOLLOUT=" << (events&EPOLLOUT) << ")" << std::endl;
                // std::cout << "  准备获取 g_conn_mutex" << std::endl;
                pthread_mutex_lock(&g_conn_mutex);
                // std::cout << "  已获取 g_conn_mutex" << std::endl;
                auto it=g_conn_map.find(fd);
                if(it==g_conn_map.end()){
                    pthread_mutex_unlock(&g_conn_mutex);
                    // std::cout << "警告：g_conn_map 中找不到 fd=" << fd << std::endl;  // 添加日志
                    continue;
                }
                pthread_mutex_unlock(&g_conn_mutex);
                // std::cout << "找到连接：fd=" << fd << std::endl;  // 添加日志
                Connection*conn=it->second;
                if(events&EPOLLIN)
                    to_recv(conn);
                if(events&EPOLLOUT)
                    to_send(conn);
                if(events&(EPOLLERR | EPOLLHUP)){
                pthread_mutex_lock(&g_conn_mutex);
                    g_conn_map.erase(conn->fd);
                    release_client(conn);
                pthread_mutex_unlock(&g_conn_mutex);
            }
            }
        }
    }
    close(reactor->epollfd);
    pthread_exit(nullptr);
}

//3. Acceptor 线程（接收新连接）

// 初始化监听 fd
int create_listen_server(int port){
    g_listenfd=socket(AF_INET,SOCK_STREAM ,0);
    if(g_listenfd<0){
        perror("socket() error!");
        return -1;
    }
    int opt = 1;
    //允许绑定处于 TIME_WAIT 状态的端口；
    if(setsockopt(g_listenfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt))==-1){
        perror("setsockopt(SO_REUSEADDR) error!");
        close(g_listenfd);
        return -1;
    }
    //允许多个独立进程绑定同一个端口
    if(setsockopt(g_listenfd,SOL_SOCKET,SO_REUSEPORT,&opt,sizeof(opt))==-1){
        perror("setsockopt(SO_REUSEAPORT) error!");
        close(g_listenfd);
        return -1;
    }
    //struct sockaddr_in servaddr;
    //memset(&servaddr,0,sizeof(servaddr));
    struct sockaddr_in servaddr={};
    servaddr.sin_family=AF_INET;
    servaddr.sin_port=htons(port);
    servaddr.sin_addr.s_addr=htonl(INADDR_ANY);
    if(bind(g_listenfd,(struct sockaddr*)&servaddr,sizeof(servaddr))==-1){
        perror("bind() error!");
        close(g_listenfd);
        return -1;
    }

    if(listen(g_listenfd,65535)!=0){
        perror("listen() error!");
        close(g_listenfd);
        return -1;
    }
    if(set_non_blocking(g_listenfd)==-1){
        perror("set_non_blocking() error!");
        close(g_listenfd);
        return -1;
    }
    return 0;
}

// Acceptor 线程主函数
void* accept_thread_func(void*args){
    // 创建 Acceptor 线程的 epoll 实例
    int accept_epollfd=epoll_create(1);
    if(accept_epollfd==-1){
        perror("epoll_create() error!");
        pthread_exit(nullptr);
    }
    
    // 将监听套接字注册到 epoll（边缘触发模式）
    if(epoll_operate(accept_epollfd,EPOLL_CTL_ADD,g_listenfd,EPOLLIN | EPOLLET)==-1){
        perror("epoll_ctl() error!");
        close(accept_epollfd);
        pthread_exit(nullptr);
    }
    
    struct epoll_event accept_ev;
    // std::cout << "Acceptor thread start, tid: " <<std::this_thread::get_id() << std::endl;
    
    while(true){
        // 等待监听套接字有连接事件
        int n=epoll_wait(accept_epollfd,&accept_ev,1,-1);
        if(n==-1){
            if(errno==EINTR) continue;
            perror("epoll_wait() error!");
            break;
        }
        
        // 批量接受连接（ET 模式要求：必须循环到 EAGAIN）
        while(true){
            struct sockaddr_in client_addr;
            socklen_t len=sizeof(client_addr);
            int clientfd=accept(g_listenfd,(struct sockaddr*)&client_addr,&len);
            if(clientfd==-1){
                if(errno==EINTR)    continue;
                else if(errno==EAGAIN || errno==EWOULDBLOCK)  break;  // 连接处理完
                else{
                    perror("accept() error!");
                    break;
                }
            }
            // std::cout << "New connection, fd: " << clientfd << ", client: " 
            //           << inet_ntoa(client_addr.sin_addr) << ":" << ntohs(client_addr.sin_port) << std::endl;
            if(set_non_blocking(clientfd)!=0){
                perror("set_non_blocking() error!");
                close(clientfd);
                continue;
            }
            // 将新 fd 注册到某个 IO 线程的 epoll（轮询分配）
            int reactor_idx=clientfd % IO_thread_num;
            if(epoll_operate(g_reactors[reactor_idx].epollfd,EPOLL_CTL_ADD,clientfd,EPOLLIN | EPOLLET)==-1){
                close(clientfd);
                continue;
            }

            Connection *conn=new Connection();
            conn->fd=clientfd;
            conn->peer_addr=client_addr;

            pthread_mutex_lock(&g_conn_mutex);
            g_conn_map[clientfd]=conn;
            pthread_mutex_unlock(&g_conn_mutex);  
        }
    }
    close(accept_epollfd);
    pthread_exit(nullptr);
}