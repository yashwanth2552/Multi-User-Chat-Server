#include "hash_table.h"
#include<stdio.h>
#include<stdlib.h>
#include<stdbool.h>
#include<string.h>

hashtbl* create_hashtbl(size_t len, compare compare_fn, hash hash_fn) {
    hashtbl* tbl = (hashtbl*)malloc(sizeof(hashtbl));
    if(tbl == NULL)return NULL;
    tbl->len = len;
    tbl->buckets = (hashnode**)calloc(len, sizeof(hashnode*));
    if(tbl->buckets == NULL)return NULL;
    tbl->compare = compare_fn;
    tbl->hash = hash_fn;
    return tbl;
}
bool check_key(hashtbl* tbl, void* key) {
    unsigned int hash = tbl->hash(key);
    hash = hash%tbl->len;
    hashnode* cur = tbl->buckets[hash];
    while(cur && !tbl->compare(key, cur->key)) {
        printf("current node's  key:%s\n", (char*)cur->key);
        cur = cur->next;
    }
    if(cur)return true;
    return false;
}

void* get_data(hashtbl* tbl, void* key) {
    unsigned int hash = tbl->hash(key);
    hash = hash%tbl->len;
    hashnode* cur = tbl->buckets[hash];
    while(cur && !tbl->compare(cur->key, key)) {
        cur=cur->next;
    }
    if(!cur)return NULL;
    return cur->data;
}

bool insert(hashtbl* tbl, void* key, void* data) {
    if(check_key(tbl, key))return false;
    unsigned int hash = tbl->hash(key);
    hash = hash%tbl->len;
    printf("Entered insert:%s, user_fd:%d, hash:%d\n", (char*)key, *(int*)data, hash); 
    hashnode* cur = (hashnode*)(malloc(sizeof(hashnode)));
    cur->key = key;
    cur->data = data;
    cur->prev = NULL;
    cur->next = tbl->buckets[hash];
    if(tbl->buckets[hash]) {
        tbl->buckets[hash]->prev = cur;
    }
    tbl->buckets[hash] = cur;
    return true;
}

bool delete(hashtbl* tbl, void* key) {
    unsigned int hash = tbl->hash(key);
    hash = hash%tbl->len;
    hashnode* cur = tbl->buckets[hash];

    while(cur && !tbl->compare(cur->key, key)) {
        cur = cur->next;
    }
    if(cur == NULL) return false;
    
    if(cur == tbl->buckets[hash]) {
        tbl->buckets[hash] = tbl->buckets[hash]->next;
        if(tbl->buckets[hash])tbl->buckets[hash]->prev = NULL;
    } else {
        cur->prev->next = cur->next;
        if(cur->next)cur->next->prev = cur->prev;
    }
    void* free_key = cur->key;
    free(free_key);
//    free(cur->data);
//    free(cur);
    return true;
}
