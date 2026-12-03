#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "lexer.h"
#include "navigation.h" // #part 2 navigation

//main needs to take in arguments (argc, argv) and check if they match a FAT32 filesystem

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <filesystem_image>\n", argv[0]);
        return 1;
    }
    char *filesystem_image = argv[1];
    printf("Valid FAT32 filesystem: %s\n", filesystem_image);
    //need to open the filesystem image for reading
    FILE *fs = fopen(filesystem_image, "rb");
    if (!fs) {
        perror("Error opening filesystem image");
        return 1;
    }
    //main shell loop
    while (1) {
		printf("%s%s/> ", argv[1], cwd_path); // #part 2 navigation - show current path in prompt

		char *input = get_input();
		tokenlist *tokens = get_tokens(input);

        //reading bpb
        BPB bpb;
        fseek(fs, 0, SEEK_SET);
        fread(&bpb, sizeof(BPB), 1, fs);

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
            cmd_cd(tokens, fs, &bpb);
        }
        // #part 2 navigation - ls command
        else if(strcmp(tokens->items[0], "ls") == 0) {
            cmd_ls(tokens, fs, &bpb);
        }
        // #part 3 create - mkdir command
        else if(strcmp(tokens->items[0], "mkdir") == 0) {
            cmd_mkdir(tokens, fs, &bpb);
        }
        // #part 3 create - creat command
        else if(strcmp(tokens->items[0], "creat") == 0) {
            cmd_creat(tokens, fs, &bpb);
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