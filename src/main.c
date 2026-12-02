#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "lexer.h"
#include "bpb.h"

//main needs to take in arguments (argc, argv) and check if they match a FAT32 filesystem

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <filesystem_image>\n", argv[0]);
        return 1;
    }
    char *filesystem_image = argv[1];
    if (!is_fat32(filesystem_image)) {
        fprintf(stderr, "Error: %s is not a valid FAT32 filesystem\n", filesystem_image);
        return 1;
    }
    printf("Valid FAT32 filesystem: %s\n", filesystem_image);
    //need to open the filesystem image for reading
    FILE *fs = fopen(filesystem_image, "rb");
    if (!fs) {
        perror("Error opening filesystem image");
        return 1;
    }
    //main shell loop
    while (1) {
		printf("%s> ", argv[1]);

		char *input = get_input();
		tokenlist *tokens = get_tokens(input);

		// Process tokens here (e.g., execute commands)
        if(strcmp(tokens->token, "info") == 0) {
            // Handle the "info" command here
            printf("Bytes per sector: %d\n", );
            printf("Sectors per cluster: %d\n", );
            printf("Total clusters in data region: %d\n", );
            printf("# of entries in one FAT: %d\n", );
            printf("Size of Image (bytes): %d\n", );
            printf("Root Cluster: %d\n", );

        }
        if(strcmp(tokens->token, "exit") == 0) {
            // Handle the "info" command here
            fclose(fs);
            free(input);
	    	free_tokens(tokens);
            return 0;
        }

		free(input);
		free_tokens(tokens);
	}
    fclose(fs);
	return 0;
}