#include "create.h"
#include "navigation.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ATTR_DIRECTORY 0x10
#define ATTR_VOLUME_ID 0x08
#define ATTR_ARCHIVE 0x20
#define ATTR_LONG_NAME 0x0F
#define DIR_ENTRY_SIZE 32
#define FAT_MASK 0x0FFFFFFF
#define FAT_EOC 0x0FFFFFFF
#define ENTRY_FREE 0xE5
#define ENTRY_END 0x00

//returns cluster amount
unsigned int cluster_count(const BPB *bpb) {
    unsigned int data_sectors = bpb->BPB_TotSec32 - (bpb->BPB_RsvdSecCnt + (unsigned int)bpb->BPB_NumFATs * bpb->BPB_FATSz32);
    return data_sectors / bpb->BPB_SecPerClus;
}

//returns the fat offset
long fat_offset(const BPB *bpb, unsigned int cluster, unsigned int fat_index) {
    unsigned int fat_sector = bpb->BPB_RsvdSecCnt + fat_index * bpb->BPB_FATSz32;
    return (long)fat_sector * bpb->BPB_BytsPerSec + (long)cluster * 4;
}

//returns cluster offset
long cluster_offset(const BPB *bpb, unsigned int cluster) {
    unsigned int first_data_sector = bpb->BPB_RsvdSecCnt + (unsigned int)bpb->BPB_NumFATs * bpb->BPB_FATSz32;
    unsigned int sector = first_data_sector + (cluster - 2) * bpb->BPB_SecPerClus;
    return (long)sector * bpb->BPB_BytsPerSec;
}

//reads fat entry and stores it in value
int read_fat_entry(FILE *fs, const BPB *bpb, unsigned int cluster, unsigned int *value) {
    unsigned int fat_index = 0;
    if (bpb->BPB_ExtFlags & 0x0080) {
        fat_index = bpb->BPB_ExtFlags & 0x000F;
        if (fat_index >= bpb->BPB_NumFATs)
            return -1;
    }

    unsigned int raw = 0;
    fseek(fs, fat_offset(bpb, cluster, fat_index), SEEK_SET);
    fread(&raw, sizeof(raw), 1, fs);
    *value = raw & FAT_MASK;
    return 0;
}

//writes in fat entry using the value
int write_fat_entry(FILE *fs, const BPB *bpb, unsigned int cluster, unsigned int value) {
    unsigned int first_fat = 0;
    unsigned int fat_count = bpb->BPB_NumFATs;
    if (bpb->BPB_ExtFlags & 0x0080) {
        first_fat = bpb->BPB_ExtFlags & 0x000F;
        if (first_fat >= fat_count)
            return -1;
        fat_count = first_fat + 1;
    }

    for (unsigned int i = first_fat; i < fat_count; i++) {
        unsigned int raw = 0;
        long offset = fat_offset(bpb, cluster, i);
        fseek(fs, offset, SEEK_SET);
        fread(&raw, sizeof(raw), 1, fs);
        raw = (raw & ~FAT_MASK) | (value & FAT_MASK);
        fseek(fs, offset, SEEK_SET);
        fwrite(&raw, sizeof(raw), 1, fs);
    }
    return 0;
}

//returns the next free cluster
int find_next_free_cluster(FILE *fs, BPB *bpb) {
    unsigned int max_cluster = cluster_count(bpb) + 1;
    unsigned int fat_entries = bpb->BPB_FATSz32 * bpb->BPB_BytsPerSec / 4;
    if (max_cluster >= fat_entries)
        max_cluster = fat_entries - 1;

    for (unsigned int cluster = 2; cluster <= max_cluster; cluster++) {
        unsigned int value;
        if (read_fat_entry(fs, bpb, cluster, &value) != 0)
            return -1;
        if (value == 0)
            return (int)cluster;
    }
    return -1;
}

//formats the name, rejecting if bigger than 8 chars
int format_short_name(const char *input, char output[11]) {
    size_t len = strlen(input);
    if (len == 0 || len > 8 || strchr(input, '.') != NULL || strcmp(input, ".") == 0 || strcmp(input, "..") == 0)
        return -1;
    memset(output, ' ', 11);
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)input[i];
        if (!isalnum(c) && strchr("$%'-_@~`!(){}^#&", c) == NULL)
            return -1;
        output[i] = (char)toupper(c);
    }
    return 0;
}

//checks if cluster is valid
int valid_cluster(unsigned int cluster, const BPB *bpb) {
    return cluster >= 2 && cluster <= cluster_count(bpb) + 1;
}

//finds the slot for a parent directory entry
int find_parent_slot(FILE *fs, const BPB *bpb, unsigned int parent, const char name[11], long *slot_offset, unsigned int *last_cluster) {
    unsigned int per_cluster = (unsigned int)bpb->BPB_BytsPerSec * bpb->BPB_SecPerClus / DIR_ENTRY_SIZE;
    unsigned int cluster = parent;
    long reusable_slot = -1;
    unsigned int traversed = 0;
    *last_cluster = parent;

    while (valid_cluster(cluster, bpb) && traversed++ <= cluster_count(bpb)) {
        *last_cluster = cluster;
        for (unsigned int i = 0; i < per_cluster; i++) {
            long offset = cluster_offset(bpb, cluster) + (long)i * DIR_ENTRY_SIZE;
            DirEntry entry = {0};
            fseek(fs, offset, SEEK_SET);
            fread(&entry, sizeof(entry), 1, fs);

            unsigned char first = (unsigned char)entry.DIR_Name[0];
            if (first == ENTRY_END) {
                if (reusable_slot < 0)
                    reusable_slot = offset;
                *slot_offset = reusable_slot;
                return 0;
            }
            if (first == ENTRY_FREE) {
                if (reusable_slot < 0)
                    reusable_slot = offset;
                continue;
            }
            if ((entry.DIR_Attr & ATTR_LONG_NAME) == ATTR_LONG_NAME || (entry.DIR_Attr & ATTR_VOLUME_ID) != 0)
                continue;
            if (memcmp(entry.DIR_Name, name, 11) == 0) {
                *slot_offset = offset;
                return 1;
            }
        }

        unsigned int next;
        if (read_fat_entry(fs, bpb, cluster, &next) != 0)
            return -1;
        if (next >= 0x0FFFFFF8) {
            *slot_offset = reusable_slot;
            return 0;
        }
        cluster = next;
    }
    return -1;
}

//zeros out a cluster
int zero_cluster(FILE *fs, const BPB *bpb, unsigned int cluster) {
    size_t size = (size_t)bpb->BPB_BytsPerSec * bpb->BPB_SecPerClus;
    unsigned char *zeros = calloc(size, 1);
    if (zeros == NULL)
        return -1;
    long offset = cluster_offset(bpb, cluster);
    fseek(fs, offset, SEEK_SET);
    fwrite(zeros, 1, size, fs);
    free(zeros);
    return 0;
}

//sets the cluster for a directory entry
void set_entry_cluster(DirEntry *entry, unsigned int cluster) {
    entry->DIR_FstClusHI = (unsigned short)(cluster >> 16);
    entry->DIR_FstClusLO = (unsigned short)(cluster & 0xFFFF);
}

//writes to directory entry at a given offset
int write_directory_entry(FILE *fs, long offset, const DirEntry *entry) {
    fseek(fs, offset, SEEK_SET);
    fwrite(entry, sizeof(*entry), 1, fs);
    return 0;
}

//runs to make a new directory
void cmd_mkdir(tokenlist *tokens, FILE *fs, BPB *bpb) {
    //error checking
    if (tokens == NULL || tokens->size != 2) {
        fprintf(stderr, "Error: usage: mkdir NAME\n");
        return;
    }
    //error checking
    if (bpb->BPB_SecPerClus == 0 || bpb->BPB_BytsPerSec == 0 || bpb->BPB_NumFATs == 0 || bpb->BPB_FATSz32 == 0 || !valid_cluster(cwd_cluster, bpb)) {
        fprintf(stderr, "Error: invalid FAT32 filesystem state\n");
        return;
    }

    char short_name[11];
    //error checking with the name
    if (format_short_name(tokens->items[1], short_name) != 0) {
        fprintf(stderr, "Error: '%s' is not a valid 8.3 directory name\n",
                tokens->items[1]);
        return;
    }

    long parent_slot;
    unsigned int parent_last;
    int lookup = find_parent_slot(fs, bpb, cwd_cluster, short_name, &parent_slot, &parent_last);
    //checking for dups
    if (lookup == 1) {
        fprintf(stderr, "Error: '%s' already exists\n", tokens->items[1]);
        return;
    }
    if (lookup < 0) {
        fprintf(stderr, "Error: failed to scan the current directory\n");
        return;
    }

    int child_cluster = find_next_free_cluster(fs, bpb);
    if (child_cluster < 0) {
        fprintf(stderr, "Error: no free clusters\n");
        return;
    }
    if (write_fat_entry(fs, bpb, (unsigned int)child_cluster, FAT_EOC) != 0 || zero_cluster(fs, bpb, (unsigned int)child_cluster) != 0) {
        fprintf(stderr, "Error: failed to allocate directory cluster\n");
        return;
    }

    DirEntry dot_entry;
    memset(&dot_entry, 0, sizeof(dot_entry));
    memset(dot_entry.DIR_Name, ' ', sizeof(dot_entry.DIR_Name));
    dot_entry.DIR_Name[0] = '.';
    dot_entry.DIR_Attr = ATTR_DIRECTORY;
    set_entry_cluster(&dot_entry, (unsigned int)child_cluster);
    if (write_directory_entry(fs, cluster_offset(bpb, (unsigned int)child_cluster), &dot_entry) != 0) {
        fprintf(stderr, "Error: failed to initialize directory entries\n");
        return;
    }

    DirEntry dotdot_entry = dot_entry;
    dotdot_entry.DIR_Name[1] = '.';
    set_entry_cluster(&dotdot_entry, cwd_cluster == bpb->BPB_RootClus ? 0 : cwd_cluster);
    if (write_directory_entry(fs, cluster_offset(bpb, (unsigned int)child_cluster) + DIR_ENTRY_SIZE, &dotdot_entry) != 0) {
        fprintf(stderr, "Error: failed to initialize directory entries\n");
        return;
    }

    //if the parent slot is less than 0, find the next free cluster and write it to the FAT
    if (parent_slot < 0) {
        int extra_cluster = find_next_free_cluster(fs, bpb);
        if (extra_cluster < 0 || write_fat_entry(fs, bpb, (unsigned int)extra_cluster, FAT_EOC) != 0 || zero_cluster(fs, bpb, (unsigned int)extra_cluster) != 0 || write_fat_entry(fs, bpb, parent_last, (unsigned int)extra_cluster) != 0) {
            fprintf(stderr, "Error: failed to extend current directory\n");
            return;
        }
        parent_slot = cluster_offset(bpb, (unsigned int)extra_cluster);
    }

    DirEntry new_entry;
    memset(&new_entry, 0, sizeof(new_entry));
    memcpy(new_entry.DIR_Name, short_name, sizeof(short_name));
    new_entry.DIR_Attr = ATTR_DIRECTORY;
    set_entry_cluster(&new_entry, (unsigned int)child_cluster);
    if (write_directory_entry(fs, parent_slot, &new_entry) != 0 || fflush(fs) != 0) {
        fprintf(stderr, "Error: failed to write directory entry\n");
        return;
    }
}

//create file
void cmd_creat(tokenlist *tokens, FILE *fs, BPB *bpb) {
    //error checking
    if (tokens == NULL || tokens->size != 2) {
        fprintf(stderr, "Error: usage: creat FILENAME\n");
        return;
    }
    //error checking
    if (bpb == NULL || bpb->BPB_SecPerClus == 0 || bpb->BPB_BytsPerSec == 0 || bpb->BPB_NumFATs == 0 || bpb->BPB_FATSz32 == 0 || !valid_cluster(cwd_cluster, bpb)) {
        fprintf(stderr, "Error: invalid FAT32 filesystem state\n");
        return;
    }

    char short_name[11];
    //error checking with inputted name
    if (format_short_name(tokens->items[1], short_name) != 0) {
        fprintf(stderr, "Error: '%s' is not a valid FAT filename\n",
                tokens->items[1]);
        return;
    }

    long parent_slot;
    unsigned int parent_last;
    int lookup = find_parent_slot(fs, bpb, cwd_cluster, short_name, &parent_slot, &parent_last);
    //checking for dups
    if (lookup == 1) {
        fprintf(stderr, "Error: '%s' already exists\n", tokens->items[1]);
        return;
    }
    if (lookup < 0) {
        fprintf(stderr, "Error: failed to scan the current directory\n");
        return;
    }

    //if the parent slot is less than 0, find the next free cluster and write it to the FAT
    if (parent_slot < 0) {
        int extra_cluster = find_next_free_cluster(fs, bpb);
        if (extra_cluster < 0 || write_fat_entry(fs, bpb, (unsigned int)extra_cluster, FAT_EOC) != 0 || zero_cluster(fs, bpb, (unsigned int)extra_cluster) != 0 || write_fat_entry(fs, bpb, parent_last, (unsigned int)extra_cluster) != 0) {
            fprintf(stderr, "Error: failed to extend current directory\n");
            return;
        }
        parent_slot = cluster_offset(bpb, (unsigned int)extra_cluster);
    }

    DirEntry entry;
    memset(&entry, 0, sizeof(entry));
    memcpy(entry.DIR_Name, short_name, sizeof(short_name));
    entry.DIR_Attr = ATTR_ARCHIVE;

    if (write_directory_entry(fs, parent_slot, &entry) != 0 || fflush(fs) != 0) {
        fprintf(stderr, "Error: failed to create file entry\n");
    }
}
