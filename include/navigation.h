#ifndef NAVIGATION_H
#define NAVIGATION_H

#include <stdio.h>
#include <stdint.h>
#include "lexer.h"
#include "bpb.h"

#define MAX_PATH_LEN 256

/* Shared state, defined in main.c */
extern FILE    *fs;
extern BPB      bpb;
extern unsigned int cwd_cluster;            /* first cluster of the current directory */
extern char     cwd_path[MAX_PATH_LEN]; /* e.g. "" at root, "/DIR1/SUB" deeper */

void cmd_cd(tokenlist *tokens);
void cmd_ls(tokenlist *tokens);

#endif