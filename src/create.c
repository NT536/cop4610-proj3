#include "create.h"
#include "navigation.h"
#include <string.h>
#include <stdio.h>


void cmd_mkdir(tokenlist *tokens, FILE *fs, BPB *bpb) {
    // Implementation for the "mkdir" command goes here
    DirEntry tempentry;
    //test if directory already exists
    
    //test if space for new directory entry exists
    
}

void cmd_creat(tokenlist *tokens, FILE *fs, BPB *bpb) {
    // Implementation for the "creat" command goes here
}

int find_next_free_cluster(FILE *fs, BPB *bpb) {
    // Implementation to find the next free cluster in the FAT32 filesystem
    unsigned int cluster;
    fseek(fs, bpb->BPB_RsvdSecCnt * bpb->BPB_BytsPerSec, SEEK_SET); 

    return -1; // Placeholder return value
}

