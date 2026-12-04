#include "navigation.h"
#include <ctype.h>
#include <string.h>

#define ATTR_VOLUME_ID 0x08
#define ATTR_DIRECTORY 0x10
#define ATTR_LONG_NAME 0x0F
#define DIR_ENTRY_SIZE 32
#define ENTRY_FREE     0xE5 /* first name byte of a deleted entry */
#define ENTRY_END      0x00 /* first name byte: no more entries follow */
#define FAT_MASK       0x0FFFFFFF
#define FAT_EOC        0x0FFFFFF8 /* values >= this mark end of chain */

/* One 32-byte FAT32 short directory entry */
typedef struct __attribute__((packed)) {
    unsigned char     DIR_Name[11];
    unsigned char  DIR_Attr;
    unsigned char  DIR_NTRes;
    unsigned char  DIR_CrtTimeTenth;
    unsigned short DIR_CrtTime;
    unsigned short DIR_CrtDate;
    unsigned short DIR_LstAccDate;
    unsigned short DIR_FstClusHI;
    unsigned short DIR_WrtTime;
    unsigned short DIR_WrtDate;
    unsigned short DIR_FstClusLO;
    unsigned int DIR_FileSize;
} DirEntry;

/* Byte offset in the image where a data cluster begins */
static long cluster_offset(unsigned int cluster) {
    long first_data_sector = bpb.BPB_RsvdSecCnt + (long)bpb.BPB_NumFATs * bpb.BPB_FATSz32;
    long sector = first_data_sector + (long)(cluster - 2) * bpb.BPB_SecPerClus;
    return sector * bpb.BPB_BytsPerSec;
}

/* True if the value points to a real data cluster (not free / end of chain) */
static int is_valid_cluster(unsigned int cluster) {
    cluster &= FAT_MASK;
    return cluster >= 2 && cluster < FAT_EOC;
}

/* Next cluster in a chain, read from the first FAT */
static unsigned int next_cluster(unsigned int cluster) {
    unsigned int value = 0;
    long offset = (long)bpb.BPB_RsvdSecCnt * bpb.BPB_BytsPerSec + (long)cluster * 4;
    fseek(fs, offset, SEEK_SET);
    fread(&value, sizeof(value), 1, fs);
    return value & FAT_MASK;
}

/* True for entries that aren't real files/dirs: deleted, long-name, volume label */
static int is_skippable(const DirEntry *entry) {
    if ((unsigned char)entry->DIR_Name[0] == ENTRY_FREE)
        return 1;
    if ((entry->DIR_Attr & ATTR_LONG_NAME) == ATTR_LONG_NAME)
        return 1;
    if (entry->DIR_Attr & ATTR_VOLUME_ID)
        return 1;
    return 0;
}

/* Converts a typed name to the 11-byte, uppercase, space-padded on-disk form */
static int format_name(const char *input, char out[11]) {
    size_t len = strlen(input);
    if (len == 0 || len > 11)
        return -1;
    memset(out, ' ', 11);
    for (size_t i = 0; i < len; i++)
        out[i] = (char)toupper((unsigned char)input[i]);
    return 0;
}

/* Copies an entry's name with trailing spaces removed */
static void display_name(const DirEntry *entry, char out[12]) {
    int len = 11;
    while (len > 0 && entry->DIR_Name[len - 1] == ' ')
        len--;
    memcpy(out, entry->DIR_Name, len);
    out[len] = '\0';
}

/*
 * Visits every real entry in a directory, following its cluster chain.
 * If target is non-NULL, stops at the entry whose name matches and copies it
 * into found (returns 1). If target is NULL, prints each name (ls).
 */
static int walk_dir(unsigned int dir_cluster, const char *target, DirEntry *found) {
    unsigned int per_cluster = (unsigned int)bpb.BPB_BytsPerSec * bpb.BPB_SecPerClus / DIR_ENTRY_SIZE;
    unsigned int cluster = dir_cluster;
    DirEntry entry;
    char name[12];

    while (is_valid_cluster(cluster)) {
        for (unsigned int i = 0; i < per_cluster; i++) {
            fseek(fs, cluster_offset(cluster) + (long)i * DIR_ENTRY_SIZE, SEEK_SET);
            if (fread(&entry, sizeof(entry), 1, fs) != 1)
                return 0;
            if ((unsigned char)entry.DIR_Name[0] == ENTRY_END)
                return 0;
            if (is_skippable(&entry))
                continue;

            if (target == NULL) {
                display_name(&entry, name);
                printf("%s\n", name);
            } else if (memcmp(entry.DIR_Name, target, 11) == 0) {
                *found = entry;
                return 1;
            }
        }
        cluster = next_cluster(cluster);
    }
    return 0;
}

/* cd [DIRNAME]: changes the current working directory */
void cmd_cd(tokenlist *tokens) {
    char disk_name[11];
    char name[12];
    DirEntry entry;

    if (tokens->size != 2) {
        fprintf(stderr, "Error: usage: cd [DIRNAME]\n");
        return;
    }
    const char *arg = tokens->items[1];
    if (format_name(arg, disk_name) != 0) {
        fprintf(stderr, "Error: invalid directory name '%s'\n", arg);
        return;
    }

    /* The root directory has no "." or ".." entries, so stay put */
    if (cwd_cluster == bpb.BPB_RootClus && (strcmp(arg, ".") == 0 || strcmp(arg, "..") == 0))
        return;

    if (!walk_dir(cwd_cluster, disk_name, &entry)) {
        fprintf(stderr, "Error: '%s' does not exist\n", arg);
        return;
    }
    if (!(entry.DIR_Attr & ATTR_DIRECTORY)) {
        fprintf(stderr, "Error: '%s' is not a directory\n", arg);
        return;
    }
    if (strcmp(arg, ".") == 0)
        return;

    unsigned int target = ((unsigned int)entry.DIR_FstClusHI << 16) | entry.DIR_FstClusLO;
    if (target == 0) /* ".." pointing at the root stores cluster 0 */
        target = bpb.BPB_RootClus;

    if (strcmp(arg, "..") == 0) {
        char *last = strrchr(cwd_path, '/');
        if (last != NULL)
            *last = '\0';
    } else {
        display_name(&entry, name);
        if (strlen(cwd_path) + 1 + strlen(name) >= MAX_PATH_LEN) {
            fprintf(stderr, "Error: path too long\n");
            return;
        }
        strcat(cwd_path, "/");
        strcat(cwd_path, name);
    }
    cwd_cluster = target;
}

/* ls: lists every entry in the current working directory, including . and .. */
void cmd_ls(tokenlist *tokens) {
    if (tokens->size != 1) {
        fprintf(stderr, "Error: usage: ls\n");
        return;
    }
    walk_dir(cwd_cluster, NULL, NULL);
}