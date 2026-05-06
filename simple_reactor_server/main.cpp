// main.cpp 修改后
#include "main1.h"
#include <sys/wait.h>  // 添加 wait() 头文件

int main(int argc,char*argv[]){
    if(argc!=2){
        return -1;
    }
    if(create_listen_server(atoi(argv[1]))!=0){
        perror("create_listen_server() error!");
        return -1;
    }
    
    int process_num=16;  // 16 个子进程
    pid_t parent_pid=getpid();
    
    // 创建多个子进程
    for(int i=0;i<process_num;++i){
        pid_t pid=fork();
        if(pid==-1){
            perror("fork() error!");
            close(g_listenfd);
            return -1;
        }
        else if(pid==0){
            // 子进程：break 跳出循环，执行下面的线程创建
            srand((unsigned int)time(nullptr)^getpid());
            break;
        }
    }
    
    // 父进程等待子进程，子进程创建线程
    if(getpid()==parent_pid){
        // 父进程：等待所有子进程
        int status;
        for(int i=0;i<process_num;++i){
            wait(&status);
        }
        close(g_listenfd);
    }
    else{
        // 子进程：创建 IO 线程池
        for(int i=0;i<IO_thread_num;++i){
            if(pthread_create(&g_reactors[i].pid,nullptr,reactor_thread_func,&g_reactors[i])!=0){
                perror("pthread_create() error!");
                close(g_listenfd);
                return 1;
            }
        }
        
        // 创建 Acceptor 线程
        pthread_t accept_pid;
        if(pthread_create(&accept_pid,nullptr,accept_thread_func,nullptr)!=0){
            perror("pthread_create() error!");
            close(g_listenfd);
            return 1;
        }
        
        // 等待线程退出
        pthread_join(accept_pid,nullptr);
        for(int i=0;i<IO_thread_num;++i){
            pthread_join(g_reactors[i].pid,nullptr);
        }
        
        close(g_listenfd);
    }
    
    return 0;
}