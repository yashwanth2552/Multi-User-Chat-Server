#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/select.h>
#include <sys/epoll.h>

#include "hash_table.h"
#include "client_buffer.h"

#define MAX_READY_EVENTS 1000
#define HASHTBL_LEN 1024
#define MAX_BUF_SIZE 1024

hashtbl* uname_map;
hashtbl* fd_map;
int num_connections = 0;

bool compare_str(void* a, void* b) {
    return (strcmp((char*)a, (char*)b) == 0);
}

bool compare_int(void* a, void* b) {
    int x = *(int*)a;
    int y = *(int*)b;
    return (x == y);
}

unsigned int hash_str(void* key) {
    char* a = (char*)key;
    unsigned long hash = 5381;
    int c;
    while((c = *a++)) {
        hash = (hash<<5) + hash + c;
    }
    return (unsigned int)hash;
}

unsigned int hash_int(void* key) {
    return *(unsigned int*)key;
}

bool init_hashtbl(hashtbl* u_map, hashtbl* f_map) {
    uname_map = create_hashtbl(HASHTBL_LEN, compare_str, hash_str);
    if(uname_map == NULL) return false;
    fd_map = create_hashtbl(HASHTBL_LEN, compare_int, hash_int);
    if(fd_map == NULL) return false;
    return true;
}

void accept_connection(int server_fd, int epfd) {
    struct sockaddr_in user_addr;
    socklen_t len = sizeof(user_addr);
    memset(&user_addr, 0, sizeof(user_addr));

    int user_fd = accept(server_fd, (struct sockaddr*)&user_addr, &len);
    num_connections++;
    struct epoll_event ev;
    ev.events = EPOLLIN|EPOLLRDHUP |EPOLLERR | EPOLLHUP;
    ev.data.fd = user_fd;
    epoll_ctl(epfd, EPOLL_CTL_ADD, user_fd, &ev);
    char* username_prompt = "Enter your username:";
    int actual_len = strlen(username_prompt);
    int total_sent = 0;
    while(total_sent < actual_len) {
        int sent = send(user_fd, username_prompt + total_sent, actual_len - total_sent, 0);
        if (sent <= 0) break;
        total_sent += sent;
    }

    int* user_fd_ptr = (int*)malloc(sizeof(int));
    *user_fd_ptr = user_fd;
    
    client_buf* cl_buf = (client_buf*)malloc(sizeof(client_buf));
    cl_buf->uname = NULL;
    cl_buf->buf = NULL;
    cl_buf->cur_buf_size = 0;
    cl_buf->max_buf_size = MAX_BUF_SIZE;
    
    if(!insert(fd_map, user_fd_ptr, cl_buf)) {
        printf("Failed to create hashnode entry for user_fd:%d\n", user_fd);
    } 
    printf("Accepted connection:%d\n", ntohs(user_addr.sin_port));
}

char* form_msg(int sender_fd, char* msg) {
    char* sender_uname = ((client_buf*)(get_data(fd_map, &sender_fd)))->uname;
    int sender_uname_len = strlen(sender_uname);
    int msg_len = strlen(msg);
    char* send_msg = malloc(msg_len + sender_uname_len + 3);
    memcpy(send_msg, sender_uname, sender_uname_len);
    send_msg[sender_uname_len] = ':';
    memcpy(send_msg + sender_uname_len + 1, msg, msg_len);
    send_msg[msg_len + sender_uname_len + 1] = '\n';
    send_msg[msg_len + sender_uname_len + 2] = '\0';
    printf("Final form_msg:%s", send_msg);
    return send_msg;
}

bool send_msg_to_fd(int receiver_fd, char* msg) {
    int total_sent_bytes = 0;
    int msg_len = strlen(msg);
    while(total_sent_bytes < msg_len) {
        int sent_bytes = send(receiver_fd, msg + total_sent_bytes, msg_len - total_sent_bytes, 0);
        if (sent_bytes <= 0) return false;
        total_sent_bytes += sent_bytes;
    }
    return true;
}

void broadcast(int fd, char* send_msg) {
    for (size_t i = 0; i < fd_map->len; i++) {
        if(fd_map->buckets[i] == NULL) continue;
        hashnode* cur = fd_map->buckets[i];
        while (cur) {
            int target_fd = *(int*)cur->key;
            if (target_fd != fd) {
                if (!send_msg_to_fd(target_fd, send_msg)) {
                    printf("Connection closed abruptly to user_fd:%d\n", target_fd);
                }
            }
            cur = cur->next;
        }
    }
}

void send_personal_msg(int sender_fd, char* receiver_uname, char* send_msg) {
    printf("send_personal_msg, receiver_uname:%s, send_msg:%s\n", receiver_uname, send_msg);
    printf("\ncheck1\n");
    int* receiver_fd_ptr = (int*)(get_data(uname_map, receiver_uname));
    printf("\ncheck2\n");
    if (receiver_fd_ptr == NULL) {
        char uname_not_found[MAX_BUF_SIZE];
        snprintf(uname_not_found, sizeof(uname_not_found), "username not found %s\n", receiver_uname);
        send_msg_to_fd(sender_fd, uname_not_found);
        return;
    }
    
    char* final_send_msg = form_msg(sender_fd, send_msg);
    if (!send_msg_to_fd(*receiver_fd_ptr, final_send_msg)) {
        printf("Connection closed abruptly to user_fd:%d\n", *receiver_fd_ptr);
    }
    free(final_send_msg);
}

void send_uname_already_exists(int sender_fd, char* uname) {
    char uname_already_exists[MAX_BUF_SIZE];
    snprintf(uname_already_exists, sizeof(uname_already_exists), "Username already exists:%s\n", uname);
    send_msg_to_fd(sender_fd, uname_already_exists);
}

void left_shift(char* buf, int start_index, int len) {
    int res_len = len - start_index;
    memmove(buf, buf + start_index, res_len);
}

void parse_msg(int fd, char* buf, int start, int end) {
    if (buf[start] == '\\' && buf[start+1] == 'b') {
        char msg[end - start];
        memcpy(msg, buf + start + 2, end - start - 1);
        msg[end - start - 1] = '\0';
        char* send_msg = form_msg(fd, msg);
        broadcast(fd, send_msg);
        free(send_msg);
    } else {
        int i = start + 4;
        while(!(buf[i] == '\\' && buf[i+1] == 'u')){
            i++;
        }
        char target_uname[i - start - 3];
        memcpy(target_uname, buf + start + 4, i - start - 4);
        target_uname[i - start - 4] = '\0';
        char msg[end - i];
        memcpy(msg, buf + i + 2, end - i - 1);
        msg[end - i - 1] = '\0';
        send_personal_msg(fd, target_uname, msg);
    }
}

bool realloc_buffer(client_buf* cl_buf) {
    char* realloc_buf = realloc(cl_buf->buf, 2 * cl_buf->max_buf_size);
    if (realloc_buf == NULL) {
        return false;
    }
    cl_buf->buf = realloc_buf;
    cl_buf->max_buf_size *= 2;
    return true;
}

void read_uname(int fd, client_buf* cl_buf) {
    printf("Entered read_uname for fd:%d\n", fd);
    char buf[MAX_BUF_SIZE];
    int recvd_bytes = recv(fd, buf, MAX_BUF_SIZE, 0);
    if (recvd_bytes <= 0) return;

    if (recvd_bytes + cl_buf->cur_buf_size >= cl_buf->max_buf_size) {
        if (!realloc_buffer(cl_buf)) {
            printf("Failed to reallocate buffer for user_fd:%d\n", fd);
            return;
        }
    }
    if (cl_buf->buf == NULL) {
        cl_buf->buf = malloc(cl_buf->max_buf_size);
    }
    memcpy(cl_buf->buf + cl_buf->cur_buf_size, buf, recvd_bytes);
    cl_buf->cur_buf_size += recvd_bytes;
    
    int start_index = 0;
    for(int i = 0; i < cl_buf->cur_buf_size; i++) {
        if(cl_buf->buf[i] == '\n') {
            if (start_index == 0) {
                char* uname = malloc(i + 1);
                if (uname == NULL) {
                    printf("Failed to allocate\n");
                    return;
                }
                memcpy(uname, cl_buf->buf, i);
                uname[i] = '\0';
                printf("read_uname's uname:%s\n", uname); 
                int* fd_ptr = malloc(sizeof(int));
                *fd_ptr = fd;
                printf("check point 1\n");
                if (!insert(uname_map, uname, fd_ptr)) {
                    printf("Dude, insert failed in read_uname:%d\n", fd);
                    send_uname_already_exists(fd, uname);
                    free(fd_ptr);
                    free(uname);
                    cl_buf->cur_buf_size = 0;
                    return;
                }
                printf("successfully inserted %s into uname_map\n", uname);
                cl_buf->uname = uname;
                char broadcast_msg[MAX_BUF_SIZE];
                snprintf(broadcast_msg, sizeof(broadcast_msg), "New user:%s joined the chat\n", uname);
                printf("Broadcast msg:%s", broadcast_msg);
                broadcast(fd, broadcast_msg);
                printf("New User joined!! username:%s\n", uname);
            } else {
                parse_msg(fd, cl_buf->buf, start_index, i);
            }
            start_index = i + 1;
        }
    }
    if (start_index == 0) return;
    left_shift(cl_buf->buf, start_index, cl_buf->cur_buf_size);
    cl_buf->cur_buf_size = cl_buf->cur_buf_size - start_index;
}

void read_non_uname_msg(int sender_fd, client_buf* cl_buf) {
    char buf[MAX_BUF_SIZE];
    int recvd_bytes = recv(sender_fd, buf, MAX_BUF_SIZE, 0);
    if (recvd_bytes <= 0) return;

    if (cl_buf->cur_buf_size + recvd_bytes >= cl_buf->max_buf_size) {
        if(!realloc_buffer(cl_buf)) {
            printf("Failed to reallocate buffer for user_fd:%d\n", sender_fd);
            return;
        }
    }
    memcpy(cl_buf->buf + cl_buf->cur_buf_size, buf, recvd_bytes);
    cl_buf->cur_buf_size += recvd_bytes;
    printf("\n read_non_uname_msg\n:");
    for(int i=0;i< cl_buf->cur_buf_size; i++){
        printf("%c ", cl_buf->buf[i]);
    } 
    printf("\n");
    int start_index = 0;
    for (int i = 0; i < cl_buf->cur_buf_size; i++) {
        if (cl_buf->buf[i] == '\n') {
            parse_msg(sender_fd, cl_buf->buf, start_index, i);
            start_index = i + 1;
        }
    }
    if(start_index == 0) return;
    left_shift(cl_buf->buf, start_index, cl_buf->cur_buf_size);
    cl_buf->cur_buf_size = cl_buf->cur_buf_size - start_index;
}

void read_msg(int fd) {
    client_buf* cl_buf = (client_buf*)get_data(fd_map, &fd);
    if(!cl_buf) return;
    if (!cl_buf->uname) {
        printf("Invoking read_uname:%d\n",fd);
        read_uname(fd, cl_buf);
    } else {
        read_non_uname_msg(fd, cl_buf);
    }
}

void clear_userfd(int fd) {
    printf("Clearing user_fd:%d\n", fd);
    client_buf* cl_buf = (client_buf*)get_data(fd_map, &fd);
    if (!cl_buf) return;
    
    char* uname = cl_buf->uname;
    char* tmp_name = NULL;
    if (uname) {
        tmp_name = malloc(strlen(uname) + 1);
        strcpy(tmp_name, uname);
    }

    if (tmp_name) {
        char broadcast_msg[MAX_BUF_SIZE];
        snprintf(broadcast_msg, sizeof(broadcast_msg), "username:%s i.e user_fd:%d left the chat", tmp_name, fd);
        broadcast(fd, broadcast_msg);
        delete(uname_map, tmp_name);
        free(tmp_name);
    }
    
    delete(fd_map, &fd);

    if (cl_buf->buf) free(cl_buf->buf);
//  if (cl_buf->uname) free(cl_buf->uname);
//  free(cl_buf);
    close(fd);
}

int main() {
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_port = htons(9090);
    server_addr.sin_family = AF_INET;
    inet_pton(AF_INET, "127.0.0.1", &server_addr.sin_addr);
    bind(server_fd, (struct sockaddr*)&server_addr, sizeof(server_addr));
    listen(server_fd, 100);

    if(!init_hashtbl(uname_map, fd_map)) {
        printf("Failed to create hashtables\n");
        return 1;
    }

    int epfd = epoll_create1(0);
    struct epoll_event ev_listen;
    ev_listen.events = EPOLLIN;
    ev_listen.data.fd = server_fd;
    epoll_ctl(epfd, EPOLL_CTL_ADD, server_fd, &ev_listen);

    struct epoll_event ev[MAX_READY_EVENTS];
    while(1) {
        int fds = epoll_wait(epfd, ev, MAX_READY_EVENTS, -1);
        if(fds < 0) {
            printf("epoll wait failed!!\n");
            return 1;
        }
        for(int i=0; i<fds; i++) {
            int fd = ev[i].data.fd;
            if(fd == server_fd) {
                accept_connection(server_fd, epfd);
            } else if(ev[i].events & (EPOLLRDHUP |EPOLLERR | EPOLLHUP)) {
                clear_userfd(fd);
            } else {
                printf("epoll wokeup for read\n");
                read_msg(fd);
            }
        }
    }
    return 0;
}

