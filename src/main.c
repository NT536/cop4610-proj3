#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lexer.h"
#include "navigation.h" // #part 2 navigation
#include "create.h"
#include "open_files.h" // #part 4 read
#include "update.h" // part 5 update
#include "delete.h" //part 6 delete

//main needs to take in arguments (argc, argv) and check if they match a FAT32 filesystem

FILE *fs;
BPB bpb;
unsigned int cwd_cluster;
char cwd_path[MAX_PATH_LEN];

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <filesystem_image>\n", argv[0]);
        return 1;
    }
    char *filesystem_image = argv[1];
    printf("Valid FAT32 filesystem: %s\n", filesystem_image);
    //need to open the filesystem image for reading
    fs = fopen(filesystem_image, "rb+");
    if (!fs) {
        perror("Error opening filesystem image");
        return 1;
    }
    if (fread(&bpb, sizeof(BPB), 1, fs) != 1) {
        fprintf(stderr, "Error reading FAT32 boot sector\n");
        fclose(fs);
        return 1;
    }
    cwd_cluster = bpb.BPB_RootClus;
    //main shell loop
    while (1) {
		printf("%s%s/> ", argv[1], cwd_path); // #part 2 navigation - show current path in prompt

		char *input = get_input();
		tokenlist *tokens = get_tokens(input);

		// Process tokens here (e.g., execute commands)
        if(strcmp(tokens->items[0], "info") == 0) {
            // Handle the "info" command
            printf("Bytes per sector: %d\n", bpb.BPB_BytsPerSec);
            printf("Sectors per cluster: %d\n", bpb.BPB_SecPerClus);
            printf("Total clusters in data region: %d\n", (bpb.BPB_TotSec32 - bpb.BPB_RsvdSecCnt - (bpb.BPB_FATSz32 * bpb.BPB_NumFATs)) / bpb.BPB_SecPerClus);
            printf("# of entries in one FAT: %d\n", bpb.BPB_FATSz32 * bpb.BPB_BytsPerSec / 4);
            printf("Size of Image (bytes): %d\n", bpb.BPB_TotSec32 * bpb.BPB_BytsPerSec);
            printf("Root Cluster: %d\n", bpb.BPB_RootClus);
        }
        // #part 2 navigation - cd command
        else if(strcmp(tokens->items[0], "cd") == 0) {
            cmd_cd(tokens);
        }
        // #part 2 navigation - ls command
        else if(strcmp(tokens->items[0], "ls") == 0) {
            cmd_ls(tokens);
        }
        // #part 3 create - mkdir command
        else if(strcmp(tokens->items[0], "mkdir") == 0) {
            cmd_mkdir(tokens, fs, &bpb);
        }
        // #part 3 create - creat command
        else if(strcmp(tokens->items[0], "creat") == 0) {
            cmd_creat(tokens, fs, &bpb);
        }
        // #part 4 read - open command
        else if(strcmp(tokens->items[0], "open") == 0) {
            cmd_open(tokens, fs, &bpb);
        }
        // #part 4 read - close command
        else if(strcmp(tokens->items[0], "close") == 0) {
            cmd_close(tokens, fs, &bpb);
        }
        // #part 4 read - lsof command
        else if(strcmp(tokens->items[0], "lsof") == 0) {
            cmd_lsof(tokens);
        }
        // #part 4 read - lseek command
        else if(strcmp(tokens->items[0], "lseek") == 0) {
            cmd_lseek(tokens, fs, &bpb);
        }
        // #part 4 read - read command
        else if(strcmp(tokens->items[0], "read") == 0) {
            cmd_read(tokens, fs, &bpb);
        }
	      // #part 5 update - write command
      	else if(strcmp(tokens->items[0], "write") == 0) {
        		cmd_write(input, tokens, fs, &bpb);
      	}
       	// #part 5 update - mv command
      	else if(strcmp(tokens->items[0], "mv") == 0) {
	        	cmd_mv(tokens, fs, &bpb);
      	}

        //part 6 delete - rm command
        else if(strcmp(tokens->items[0], "rm") == 0) {
            cmd_rm(tokens, fs, &bpb);
        }
        //part 6 delete - rmdir command
        else if(strcmp(tokens->items[0], "rmdir") == 0) {
            cmd_rmdir(tokens, fs, &bpb);
        }
        else if(strcmp(tokens->items[0], "exit") == 0) {
            // Handle the "exit" command
            fclose(fs);
            free(input);
	    	free_tokens(tokens);
            return 0;
        }
        else {
            fprintf(stderr, "Unknown command: %s\n", tokens->items[0]);
        }

		free(input);
		free_tokens(tokens);
	}
    fclose(fs);
	return 0;
}
