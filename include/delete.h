#ifndef DELETE_H
#define DELETE_H

#include <stdio.h>
#include "lexer.h"
#include "bpb.h"
#include "create.h"

void cmd_rm(tokenlist *tokens, FILE *fs, BPB *bpb);
void cmd_rmdir(tokenlist *tokens, FILE *fs, BPB *bpb);

#endif // DELETE_H