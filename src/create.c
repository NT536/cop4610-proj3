#include "create.h"
#include "navigation.h"
#include <string.h>
#include <stdio.h>


void cmd_mkdir(tokenlist *tokens, FILE *fs, BPB *bpb) {
    // Implementation for the "mkdir" command goes here
    DirEntry tempentry;
    //test if space for new directory entry exists
    while(1) {
        if (fread(&tempentry, sizeof(tempentry), 1, fs) != 1)
            break;
        if ((uint8_t)tempentry.DIR_Name[0] == ENTRY_END) {
            //found space for new directory entry
            break;
        }
    }
}

void cmd_creat(tokenlist *tokens, FILE *fs, BPB *bpb) {
    // Implementation for the "creat" command goes here
}

