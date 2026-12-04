#ifndef UPDATE_H
#define UPDATE_H

#include <stdio.h>
#include "lexer.h"
#include "bpb.h"

// write to a file (needs raw input for spaces)
void cmd_write(char *input, tokenlist *tokens, FILE *fs, BPB *bpb);

// move or rename
void cmd_mv(tokenlist *tokens, FILE *fs, BPB *bpb);

#endif
