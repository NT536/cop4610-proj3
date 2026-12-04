#include "delete.h"
#include "create.h"
#include "navigation.h"
#include <stdio.h>
#include <string.h>

#define ATTR_DIRECTORY 0x10
#define ATTR_VOLUME_ID 0x08
#define ATTR_LONG_NAME 0x0F
#define DIR_ENTRY_SIZE 32
#define FAT_EOC 0x0FFFFFF8
#define FAT_MASK 0x0FFFFFFF
#define ENTRY_DELETED 0xE5
#define ENTRY_END 0x00

//removing data from cluster
static int release_cluster_chain(FILE *fs, BPB *bpb, unsigned int first_cluster) {
    if (first_cluster == 0)
        return 0;

    unsigned int max_clusters = cluster_count(bpb);
    unsigned int cluster = first_cluster;
    unsigned int chain_length = 0;
    unsigned int next;

    //checking length of cluster to be examined
    while (1) {
        if (chain_length >= max_clusters || !valid_cluster(cluster, bpb) || read_fat_entry(fs, bpb, cluster, &next) != 0)
            return -1;
        chain_length++;
        if (next >= FAT_EOC)
            break;
        if (!valid_cluster(next, bpb))
            return -1;
        cluster = next;
    }

    cluster = first_cluster;
    //reading fat entry and writing 0 to it, if not valid cluster, return -1
    for (unsigned int i = 0; i < chain_length; i++) {
        if (read_fat_entry(fs, bpb, cluster, &next) != 0 || write_fat_entry(fs, bpb, cluster, 0) != 0)
            return -1;
        if (i + 1 < chain_length)
            cluster = next;
    }
    return 0;
}

static int directory_is_empty(FILE *fs, BPB *bpb, unsigned int first_cluster) {
    unsigned int entries_per_cluster = (unsigned int)bpb->BPB_BytsPerSec * bpb->BPB_SecPerClus / DIR_ENTRY_SIZE;
    unsigned int max_clusters = cluster_count(bpb);
    unsigned int cluster = first_cluster;
    unsigned int traversed = 0;
    char dot_name[11];
    char dotdot_name[11];

    //error checking for valid cluster and entries per cluster
    if (entries_per_cluster == 0 || !valid_cluster(cluster, bpb))
        return -1;
    memset(dot_name, ' ', sizeof(dot_name));
    memset(dotdot_name, ' ', sizeof(dotdot_name));
    dot_name[0] = '.';
    dotdot_name[0] = '.';
    dotdot_name[1] = '.';

    //checking for any entries at all in directory
    while (traversed < max_clusters && valid_cluster(cluster, bpb)) {
        traversed++;
        for (unsigned int i = 0; i < entries_per_cluster; i++) {
            long offset = cluster_offset(bpb, cluster) + (long)i * DIR_ENTRY_SIZE;
            DirEntry entry = {0};
            fseek(fs, offset, SEEK_SET);
            fread(&entry, sizeof(entry), 1, fs);

            unsigned char first = (unsigned char)entry.DIR_Name[0];
            if (first == ENTRY_END)
                return 1;
            if (first == ENTRY_DELETED ||
                (entry.DIR_Attr & ATTR_LONG_NAME) == ATTR_LONG_NAME ||
                (entry.DIR_Attr & ATTR_VOLUME_ID) != 0 ||
                memcmp(entry.DIR_Name, dot_name, sizeof(dot_name)) == 0 ||
                memcmp(entry.DIR_Name, dotdot_name, sizeof(dotdot_name)) == 0)
                continue;
            return 0;
        }

        unsigned int next;
        //if not empty, return -1
        if (read_fat_entry(fs, bpb, cluster, &next) != 0)
            return -1;
        //if continued space, contiue
        if (next >= FAT_EOC)
            return 1;
        //but if not valid cluster, stop
        if (!valid_cluster(next, bpb))
            return -1;
        cluster = next;
    }
    return -1;
}

void cmd_rm(tokenlist *tokens, FILE *fs, BPB *bpb) {
    //error checking
    if (tokens == NULL || tokens->size != 2) {
        fprintf(stderr, "Error: usage: rm FILENAME\n");
        return;
    }
    //error checking
    if (fs == NULL || bpb == NULL || bpb->BPB_BytsPerSec == 0 || bpb->BPB_SecPerClus == 0 || bpb->BPB_NumFATs == 0 || bpb->BPB_FATSz32 == 0 || !valid_cluster(cwd_cluster, bpb)) {
        fprintf(stderr, "Error: invalid FAT32 filesystem state\n");
        return;
    }

    char short_name[11];
    //error checking for valid name fat32 file
    if (format_short_name(tokens->items[1], short_name) != 0) {
        fprintf(stderr, "Error: '%s' is not a valid FAT filename\n", tokens->items[1]);
        return;
    }

    long entry_offset;
    unsigned int last_cluster;
    int lookup = find_parent_slot(fs, bpb, cwd_cluster, short_name, &entry_offset, &last_cluster);
    //cant find the file in the current directory
    if (lookup == 0) {
        fprintf(stderr, "Error: '%s' does not exist\n", tokens->items[1]);
        return;
    }
    //somewhere in the process of scanning the current directory, an error occured
    if (lookup < 0) {
        fprintf(stderr, "Error: failed to scan the current directory\n");
        return;
    }

    DirEntry entry = {0};
    //finding and reading the directory for file to be removed
    fseek(fs, entry_offset, SEEK_SET);
    fread(&entry, sizeof(entry), 1, fs);
    if (entry.DIR_Attr & ATTR_DIRECTORY) {
        fprintf(stderr, "Error: '%s' is a directory\n", tokens->items[1]);
        return;
    }

    //getting first cluster of dir
    unsigned int first_cluster = (((unsigned int)entry.DIR_FstClusHI << 16) | entry.DIR_FstClusLO) & FAT_MASK;
    //error in purging cluster chain
    if (release_cluster_chain(fs, bpb, first_cluster) != 0 || fflush(fs) != 0) {
        fprintf(stderr, "Error: failed to reclaim file data\n");
        return;
    }

    entry.DIR_Name[0] = (char)ENTRY_DELETED;
    //error in writing directory entry
    if (write_directory_entry(fs, entry_offset, &entry) != 0 || fflush(fs) != 0)
        fprintf(stderr, "Error: failed to remove directory entry\n");
}

void cmd_rmdir(tokenlist *tokens, FILE *fs, BPB *bpb) {
    //error checking
    if (tokens == NULL || tokens->size != 2) {
        fprintf(stderr, "Error: usage: rmdir DIRNAME\n");
        return;
    }
    //error checking
    if (strcmp(tokens->items[1], ".") == 0 || strcmp(tokens->items[1], "..") == 0) {
        fprintf(stderr, "Error: cannot remove '%s'\n", tokens->items[1]);
        return;
    }
    //checking if file set up is in FAT32
    if (fs == NULL || bpb == NULL || bpb->BPB_BytsPerSec == 0 || bpb->BPB_SecPerClus == 0 || bpb->BPB_NumFATs == 0 || bpb->BPB_FATSz32 == 0 || !valid_cluster(cwd_cluster, bpb)) {
        fprintf(stderr, "Error: invalid FAT32 filesystem state\n");
        return;
    }

    char short_name[11];
    //checking valid name
    if (format_short_name(tokens->items[1], short_name) != 0) {
        fprintf(stderr, "Error: '%s' is not a valid directory name\n", tokens->items[1]);
        return;
    }

    long entry_offset;
    unsigned int last_cluster;
    int lookup = find_parent_slot(fs, bpb, cwd_cluster, short_name, &entry_offset, &last_cluster);
    //finding directory, if not found, error
    if (lookup == 0) {
        fprintf(stderr, "Error: '%s' does not exist\n", tokens->items[1]);
        return;
    }
    //cant look up the directory for some reason
    if (lookup < 0) {
        fprintf(stderr, "Error: failed to scan the current directory\n");
        return;
    }

    DirEntry entry = {0};
    //finding and reading the directory for directory to be removed
    fseek(fs, entry_offset, SEEK_SET);
    fread(&entry, sizeof(entry), 1, fs);
    if (!(entry.DIR_Attr & ATTR_DIRECTORY)) {
        fprintf(stderr, "Error: '%s' is not a directory\n", tokens->items[1]);
        return;
    }

    unsigned int first_cluster = (((unsigned int)entry.DIR_FstClusHI << 16) | entry.DIR_FstClusLO) & FAT_MASK;
    int empty = directory_is_empty(fs, bpb, first_cluster);
    //checking if dir is empty
    if (empty == 0) {
        fprintf(stderr, "Error: '%s' is not an empty directory\n", tokens->items[1]);
        return;
    }
    if (empty < 0) {
        fprintf(stderr, "Error: failed to inspect directory '%s'\n", tokens->items[1]);
        return;
    }
    //failure to remove directory data
    if (release_cluster_chain(fs, bpb, first_cluster) != 0 || fflush(fs) != 0) {
        fprintf(stderr, "Error: failed to reclaim directory data\n");
        return;
    }

    entry.DIR_Name[0] = (char)ENTRY_DELETED;
    //failure to remove directory entry
    if (write_directory_entry(fs, entry_offset, &entry) != 0 || fflush(fs) != 0)
        fprintf(stderr, "Error: failed to remove directory entry\n");
}