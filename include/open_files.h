#ifndef OPEN_FILES_H
#define OPEN_FILES_H

#include <stdio.h>
#include "lexer.h"
#include "bpb.h"
#include "create.h"

#define MAX_OPEN_FILES 10
#define MAX_OPEN_PATH  256
#define MODE_READ      0x1
#define MODE_WRITE     0x2

// one open file
typedef struct {
    int          in_use;
    char         disk_name[11];       // on-disk name
    char         name[12];            // name to print
    int          mode;                // read/write flags
    unsigned int offset;              // current offset
    unsigned int dir_cluster;         // dir cluster
    char         path[MAX_OPEN_PATH]; // dir path
} OpenFile;

// part 4 commands
void cmd_open(tokenlist *tokens, FILE *fs, BPB *bpb);
void cmd_close(tokenlist *tokens, FILE *fs, BPB *bpb);
void cmd_lsof(tokenlist *tokens);
void cmd_lseek(tokenlist *tokens, FILE *fs, BPB *bpb);
void cmd_read(tokenlist *tokens, FILE *fs, BPB *bpb);

// name to 11-byte disk form
int to_disk_name(const char *input, char out[11]);

// entry name without padding
void entry_name(const DirEntry *entry, char out[12]);

// first cluster of an entry
unsigned int entry_cluster(const DirEntry *entry);

// find a name in a directory
int find_dir_entry(FILE *fs, BPB *bpb, unsigned int dir_cluster, const char *name,
                   DirEntry *entry, long *offset);

// find an open file
OpenFile *find_open_file(const char *name, unsigned int dir_cluster);

// any open file in this dir?
int has_open_file_in_dir(unsigned int dir_cluster);

#endif