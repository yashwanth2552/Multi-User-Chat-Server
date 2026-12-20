#include<stdbool.h>
#include <stddef.h>

typedef struct hashnode {
    void* key;
    void* data;
    struct hashnode* prev;
    struct hashnode* next;
} hashnode;

typedef struct hashtbl {
    size_t len;
    hashnode** buckets;

    bool(*compare)(void* key1, void* key2);
    unsigned int (*hash)(void* key);
}hashtbl;

bool check_key(hashtbl* tbl, void* key);
bool insert(hashtbl* tbl, void* key, void* data);
bool delete(hashtbl* tbl, void* key);
void* get_data(hashtbl* tbl, void* key);
typedef bool (*compare)(void*, void*);
typedef unsigned int (*hash)(void*);
hashtbl* create_hashtbl(size_t len, compare compare_fn, hash hash_fn);
