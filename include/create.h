#ifndef CREATE_H
#define CREATE_H

#include <stdio.h>
#include <stdint.h>
#include "lexer.h"
#include "bpb.h"

void cmd_mkdir(tokenlist *tokens, FILE *fs, BPB *bpb);
void cmd_creat(tokenlist *tokens, FILE *fs, BPB *bpb);

#endif // CREATE_H