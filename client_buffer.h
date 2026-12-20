#include<stdlib.h>

typedef struct {
    char* uname;
    char* buf;
    size_t cur_buf_size;
    size_t max_buf_size;
} client_buf;


