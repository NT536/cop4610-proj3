#ifndef CREATE_H
#define CREATE_H

#include <stdio.h>
#include "lexer.h"
#include "bpb.h"

typedef struct __attribute__((packed)) {
    char DIR_Name[11];
    unsigned char DIR_Attr;
    unsigned char DIR_NTRes;
    unsigned char DIR_CrtTimeTenth;
    unsigned short DIR_CrtTime;
    unsigned short DIR_CrtDate;
    unsigned short DIR_LstAccDate;
    unsigned short DIR_FstClusHI;
    unsigned short DIR_WrtTime;
    unsigned short DIR_WrtDate;
    unsigned short DIR_FstClusLO;
    unsigned int DIR_FileSize;
} DirEntry;

unsigned int cluster_count(const BPB *bpb);
long fat_offset(const BPB *bpb, unsigned int cluster, unsigned int fat_index);
long cluster_offset(const BPB *bpb, unsigned int cluster);
int read_fat_entry(FILE *fs, const BPB *bpb, unsigned int cluster, unsigned int *value);
int write_fat_entry(FILE *fs, const BPB *bpb, unsigned int cluster, unsigned int value);
int find_next_free_cluster(FILE *fs, BPB *bpb);
int format_short_name(const char *input, char output[11]);
int valid_cluster(unsigned int cluster, const BPB *bpb);
int find_parent_slot(FILE *fs, const BPB *bpb, unsigned int parent, const char name[11], long *slot_offset, unsigned int *last_cluster);
int zero_cluster(FILE *fs, const BPB *bpb, unsigned int cluster);
void set_entry_cluster(DirEntry *entry, unsigned int cluster);
int write_directory_entry(FILE *fs, long offset, const DirEntry *entry);
void cmd_mkdir(tokenlist *tokens, FILE *fs, BPB *bpb);
void cmd_creat(tokenlist *tokens, FILE *fs, BPB *bpb);

#endif // CREATE_H