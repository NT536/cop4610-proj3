#include "open_files.h"
#include "navigation.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define OF_ATTR_DIRECTORY 0x10
#define OF_ATTR_VOLUME_ID 0x08
#define OF_ATTR_LONG_NAME 0x0F
#define OF_ENTRY_SIZE     32
#define OF_ENTRY_FREE     0xE5
#define OF_ENTRY_END      0x00

// open file table (max 10)
static OpenFile open_files[MAX_OPEN_FILES];

int to_disk_name(const char *input, char out[11]) {
    size_t len = strlen(input);
    if (len == 0 || len > 11)
        return -1;
    memset(out, ' ', 11);
    for (size_t i = 0; i < len; i++)
        out[i] = (char)toupper((unsigned char)input[i]);
    return 0;
}

void entry_name(const DirEntry *entry, char out[12]) {
    int len = 11;
    while (len > 0 && entry->DIR_Name[len - 1] == ' ')
        len--;
    memcpy(out, entry->DIR_Name, len);
    out[len] = '\0';
}

unsigned int entry_cluster(const DirEntry *entry) {
    return ((unsigned int)entry->DIR_FstClusHI << 16) | entry->DIR_FstClusLO;
}

int find_dir_entry(FILE *fs, BPB *bpb, unsigned int dir_cluster, const char *name,
                   DirEntry *entry, long *offset) {
    char target[11];
    unsigned int per_cluster = (unsigned int)bpb->BPB_BytsPerSec * bpb->BPB_SecPerClus
                               / OF_ENTRY_SIZE;
    unsigned int cluster = dir_cluster;
    unsigned int visited = 0;

    if (to_disk_name(name, target) != 0)
        return 0;

    while (valid_cluster(cluster, bpb) && visited++ <= cluster_count(bpb)) {
        for (unsigned int i = 0; i < per_cluster; i++) {
            DirEntry current;
            long pos = cluster_offset(bpb, cluster) + (long)i * OF_ENTRY_SIZE;
            fseek(fs, pos, SEEK_SET);
            if (fread(&current, sizeof(current), 1, fs) != 1)
                return 0;

            unsigned char first = (unsigned char)current.DIR_Name[0];
            if (first == OF_ENTRY_END)
                return 0;
            if (first == OF_ENTRY_FREE)
                continue;
            if ((current.DIR_Attr & OF_ATTR_LONG_NAME) == OF_ATTR_LONG_NAME ||
                (current.DIR_Attr & OF_ATTR_VOLUME_ID))
                continue;

            if (memcmp(current.DIR_Name, target, 11) == 0) {
                if (entry != NULL)
                    *entry = current;
                if (offset != NULL)
                    *offset = pos;
                return 1;
            }
        }
        unsigned int next;
        if (read_fat_entry(fs, bpb, cluster, &next) != 0 || next >= 0x0FFFFFF8)
            return 0;
        cluster = next;
    }
    return 0;
}

OpenFile *find_open_file(const char *name, unsigned int dir_cluster) {
    char disk_name[11];
    if (to_disk_name(name, disk_name) != 0)
        return NULL;
    for (int i = 0; i < MAX_OPEN_FILES; i++) {
        if (open_files[i].in_use && open_files[i].dir_cluster == dir_cluster &&
            memcmp(open_files[i].disk_name, disk_name, 11) == 0)
            return &open_files[i];
    }
    return NULL;
}

int has_open_file_in_dir(unsigned int dir_cluster) {
    for (int i = 0; i < MAX_OPEN_FILES; i++) {
        if (open_files[i].in_use && open_files[i].dir_cluster == dir_cluster)
            return 1;
    }
    return 0;
}

// flag string to mode
static int parse_mode(const char *flag) {
    if (strcmp(flag, "-r") == 0)
        return MODE_READ;
    if (strcmp(flag, "-w") == 0)
        return MODE_WRITE;
    if (strcmp(flag, "-rw") == 0 || strcmp(flag, "-wr") == 0)
        return MODE_READ | MODE_WRITE;
    return -1;
}

// mode to string
static const char *mode_string(int mode) {
    if (mode == (MODE_READ | MODE_WRITE))
        return "-rw";
    if (mode == MODE_READ)
        return "-r";
    return "-w";
}

// parse a number
static int parse_number(const char *text, unsigned int *out) {
    char *end;
    if (text[0] == '\0' || !isdigit((unsigned char)text[0]))
        return -1;
    unsigned long value = strtoul(text, &end, 10);
    if (*end != '\0' || value > 0xFFFFFFFFUL)
        return -1;
    *out = (unsigned int)value;
    return 0;
}

// get open file or print error
static OpenFile *lookup_open_file(FILE *fs, BPB *bpb, const char *name, DirEntry *entry) {
    unsigned int cwd = (unsigned int)cwd_cluster;
    if (!find_dir_entry(fs, bpb, cwd, name, entry, NULL)) {
        fprintf(stderr, "Error: '%s' does not exist\n", name);
        return NULL;
    }
    if (entry->DIR_Attr & OF_ATTR_DIRECTORY) {
        fprintf(stderr, "Error: '%s' is a directory\n", name);
        return NULL;
    }
    OpenFile *file = find_open_file(name, cwd);
    if (file == NULL)
        fprintf(stderr, "Error: '%s' is not open\n", name);
    return file;
}

// open a file
void cmd_open(tokenlist *tokens, FILE *fs, BPB *bpb) {
    DirEntry entry;
    unsigned int cwd = (unsigned int)cwd_cluster;

    if (tokens->size != 3) {
        fprintf(stderr, "Error: usage: open [FILENAME] [FLAGS]\n");
        return;
    }
    const char *name = tokens->items[1];
    int mode = parse_mode(tokens->items[2]);

    if (mode < 0) {
        fprintf(stderr, "Error: invalid mode '%s' (use -r, -w, -rw, or -wr)\n",
                tokens->items[2]);
        return;
    }
    if (!find_dir_entry(fs, bpb, cwd, name, &entry, NULL)) {
        fprintf(stderr, "Error: '%s' does not exist\n", name);
        return;
    }
    if (entry.DIR_Attr & OF_ATTR_DIRECTORY) {
        fprintf(stderr, "Error: '%s' is a directory\n", name);
        return;
    }
    if (find_open_file(name, cwd) != NULL) {
        fprintf(stderr, "Error: '%s' is already open\n", name);
        return;
    }

    for (int i = 0; i < MAX_OPEN_FILES; i++) {
        if (!open_files[i].in_use) {
            OpenFile *slot = &open_files[i];
            slot->in_use = 1;
            memcpy(slot->disk_name, entry.DIR_Name, 11);
            entry_name(&entry, slot->name);
            slot->mode = mode;
            slot->offset = 0;
            slot->dir_cluster = cwd;
            snprintf(slot->path, MAX_OPEN_PATH, "%s", cwd_path[0] == '\0' ? "/" : cwd_path);
            return;
        }
    }
    fprintf(stderr, "Error: too many open files (max %d)\n", MAX_OPEN_FILES);
}

// close a file
void cmd_close(tokenlist *tokens, FILE *fs, BPB *bpb) {
    unsigned int cwd = (unsigned int)cwd_cluster;

    if (tokens->size != 2) {
        fprintf(stderr, "Error: usage: close [FILENAME]\n");
        return;
    }
    const char *name = tokens->items[1];
    if (!find_dir_entry(fs, bpb, cwd, name, NULL, NULL)) {
        fprintf(stderr, "Error: '%s' does not exist\n", name);
        return;
    }
    OpenFile *file = find_open_file(name, cwd);
    if (file == NULL) {
        fprintf(stderr, "Error: '%s' is not open\n", name);
        return;
    }
    file->in_use = 0;
}

// list open files
void cmd_lsof(tokenlist *tokens) {
    int count = 0;

    if (tokens->size != 1) {
        fprintf(stderr, "Error: usage: lsof\n");
        return;
    }
    for (int i = 0; i < MAX_OPEN_FILES; i++) {
        if (!open_files[i].in_use)
            continue;
        if (count == 0)
            printf("%-6s %-12s %-5s %-10s %s\n", "INDEX", "NAME", "MODE", "OFFSET", "PATH");
        printf("%-6d %-12s %-5s %-10u %s\n", i, open_files[i].name,
               mode_string(open_files[i].mode), open_files[i].offset, open_files[i].path);
        count++;
    }
    if (count == 0)
        printf("No files are currently open.\n");
}

// set file offset
void cmd_lseek(tokenlist *tokens, FILE *fs, BPB *bpb) {
    DirEntry entry;
    unsigned int offset;

    if (tokens->size != 3) {
        fprintf(stderr, "Error: usage: lseek [FILENAME] [OFFSET]\n");
        return;
    }
    OpenFile *file = lookup_open_file(fs, bpb, tokens->items[1], &entry);
    if (file == NULL)
        return;
    if (parse_number(tokens->items[2], &offset) != 0) {
        fprintf(stderr, "Error: invalid offset '%s'\n", tokens->items[2]);
        return;
    }
    if (offset > entry.DIR_FileSize) {
        fprintf(stderr, "Error: offset %u is larger than the file size (%u bytes)\n",
                offset, entry.DIR_FileSize);
        return;
    }
    file->offset = offset;
}

// read from a file
void cmd_read(tokenlist *tokens, FILE *fs, BPB *bpb) {
    DirEntry entry;
    unsigned int size;

    if (tokens->size != 3) {
        fprintf(stderr, "Error: usage: read [FILENAME] [SIZE]\n");
        return;
    }
    OpenFile *file = lookup_open_file(fs, bpb, tokens->items[1], &entry);
    if (file == NULL)
        return;
    if (!(file->mode & MODE_READ)) {
        fprintf(stderr, "Error: '%s' is not open for reading\n", tokens->items[1]);
        return;
    }
    if (parse_number(tokens->items[2], &size) != 0) {
        fprintf(stderr, "Error: invalid size '%s'\n", tokens->items[2]);
        return;
    }

    // stop at end of file
    unsigned int file_size = entry.DIR_FileSize;
    unsigned int start = file->offset > file_size ? file_size : file->offset;
    unsigned int to_read = file_size - start;
    if (size < to_read)
        to_read = size;
    if (to_read == 0) {
        file->offset = start;
        return;
    }

    char *buffer = malloc(to_read);
    if (buffer == NULL) {
        fprintf(stderr, "Error: out of memory\n");
        return;
    }

    // skip to offset, then read
    unsigned int bytes_per_cluster = (unsigned int)bpb->BPB_BytsPerSec * bpb->BPB_SecPerClus;
    unsigned int cluster = entry_cluster(&entry);
    for (unsigned int i = 0; i < start / bytes_per_cluster && valid_cluster(cluster, bpb); i++) {
        if (read_fat_entry(fs, bpb, cluster, &cluster) != 0)
            break;
    }

    unsigned int in_cluster = start % bytes_per_cluster;
    unsigned int done = 0;
    while (done < to_read && valid_cluster(cluster, bpb)) {
        unsigned int chunk = bytes_per_cluster - in_cluster;
        if (chunk > to_read - done)
            chunk = to_read - done;
        fseek(fs, cluster_offset(bpb, cluster) + in_cluster, SEEK_SET);
        if (fread(buffer + done, 1, chunk, fs) != chunk)
            break;
        done += chunk;
        in_cluster = 0;
        if (read_fat_entry(fs, bpb, cluster, &cluster) != 0)
            break;
    }

    fwrite(buffer, 1, done, stdout);
    printf("\n");
    free(buffer);
    file->offset = start + done;
}