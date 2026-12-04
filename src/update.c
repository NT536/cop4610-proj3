#include "update.h"
#include "create.h"
#include "navigation.h"
#include "open_files.h"
#include <stdlib.h>
#include <string.h>

#define UP_ATTR_DIRECTORY 0x10
#define UP_ENTRY_SIZE     32
#define UP_ENTRY_FREE     0xE5
#define UP_FAT_EOC        0x0FFFFFFF
#define UP_FAT_END        0x0FFFFFF8 // end of chain

// get text inside quotes
static int extract_string(char *input, char **start, size_t *len) {
    char *open = strchr(input, '"');
    char *close = strrchr(input, '"');
    if (open == NULL || close == NULL || close == open)
        return -1;
    // only spaces after the quote
    for (char *p = close + 1; *p != '\0'; p++) {
        if (*p != ' ' && *p != '\t')
            return -1;
    }
    *start = open + 1;
    *len = (size_t)(close - open - 1);
    return 0;
}

// allocate a new cluster
static unsigned int allocate_cluster(FILE *fs, BPB *bpb) {
    int cluster = find_next_free_cluster(fs, bpb);
    if (cluster < 0)
        return 0;
    if (write_fat_entry(fs, bpb, (unsigned int)cluster, UP_FAT_EOC) != 0 ||
        zero_cluster(fs, bpb, (unsigned int)cluster) != 0)
        return 0;
    return (unsigned int)cluster;
}

// grow file to needed clusters
static int ensure_clusters(FILE *fs, BPB *bpb, DirEntry *entry, unsigned int needed) {
    unsigned int first = entry_cluster(entry);
    unsigned int count = 0;
    unsigned int last = 0;

    if (needed == 0)
        return 0;

    // empty file has no cluster yet
    if (!valid_cluster(first, bpb)) {
        first = allocate_cluster(fs, bpb);
        if (first == 0)
            return -1;
        set_entry_cluster(entry, first);
    }

    // count existing clusters
    unsigned int cluster = first;
    while (valid_cluster(cluster, bpb)) {
        count++;
        last = cluster;
        unsigned int next;
        if (read_fat_entry(fs, bpb, cluster, &next) != 0 || next >= UP_FAT_END)
            break;
        cluster = next;
    }

    // add clusters to the end
    while (count < needed) {
        unsigned int added = allocate_cluster(fs, bpb);
        if (added == 0)
            return -1;
        if (write_fat_entry(fs, bpb, last, added) != 0)
            return -1;
        last = added;
        count++;
    }
    return 0;
}

// write data into clusters
static int write_data(FILE *fs, BPB *bpb, const DirEntry *entry, unsigned int start,
                      const char *data, size_t len) {
    unsigned int bytes_per_cluster = (unsigned int)bpb->BPB_BytsPerSec * bpb->BPB_SecPerClus;
    unsigned int cluster = entry_cluster(entry);

    for (unsigned int i = 0; i < start / bytes_per_cluster; i++) {
        if (read_fat_entry(fs, bpb, cluster, &cluster) != 0 || !valid_cluster(cluster, bpb))
            return -1;
    }

    unsigned int in_cluster = start % bytes_per_cluster;
    size_t done = 0;
    while (done < len) {
        if (!valid_cluster(cluster, bpb))
            return -1;
        size_t chunk = bytes_per_cluster - in_cluster;
        if (chunk > len - done)
            chunk = len - done;
        fseek(fs, cluster_offset(bpb, cluster) + in_cluster, SEEK_SET);
        if (fwrite(data + done, 1, chunk, fs) != chunk)
            return -1;
        done += chunk;
        in_cluster = 0;
        if (done < len && read_fat_entry(fs, bpb, cluster, &cluster) != 0)
            return -1;
    }
    return 0;
}

// write to a file
void cmd_write(char *input, tokenlist *tokens, FILE *fs, BPB *bpb) {
    DirEntry entry;
    long entry_offset;
    char *data;
    size_t len;
    unsigned int cwd = (unsigned int)cwd_cluster;

    if (tokens->size < 3) {
        fprintf(stderr, "Error: usage: write [FILENAME] \"STRING\"\n");
        return;
    }
    const char *name = tokens->items[1];
    if (tokens->items[2][0] != '"' || extract_string(input, &data, &len) != 0) {
        fprintf(stderr, "Error: STRING must be enclosed in double quotes\n");
        return;
    }
    if (!find_dir_entry(fs, bpb, cwd, name, &entry, &entry_offset)) {
        fprintf(stderr, "Error: '%s' does not exist\n", name);
        return;
    }
    if (entry.DIR_Attr & UP_ATTR_DIRECTORY) {
        fprintf(stderr, "Error: '%s' is a directory\n", name);
        return;
    }
    OpenFile *file = find_open_file(name, cwd);
    if (file == NULL) {
        fprintf(stderr, "Error: '%s' is not open\n", name);
        return;
    }
    if (!(file->mode & MODE_WRITE)) {
        fprintf(stderr, "Error: '%s' is not open for writing\n", name);
        return;
    }
    if (len == 0)
        return;

    unsigned int start = file->offset;
    unsigned long end = (unsigned long)start + len;
    if (end > 0xFFFFFFFFUL) {
        fprintf(stderr, "Error: write would exceed the maximum FAT32 file size\n");
        return;
    }

    // grow file if needed
    unsigned int bytes_per_cluster = (unsigned int)bpb->BPB_BytsPerSec * bpb->BPB_SecPerClus;
    unsigned int needed = (unsigned int)((end + bytes_per_cluster - 1) / bytes_per_cluster);
    if (ensure_clusters(fs, bpb, &entry, needed) != 0) {
        fprintf(stderr, "Error: not enough free space to write to '%s'\n", name);
        write_directory_entry(fs, entry_offset, &entry); // save new first cluster
        fflush(fs);
        return;
    }

    if (write_data(fs, bpb, &entry, start, data, len) != 0) {
        fprintf(stderr, "Error: failed to write to '%s'\n", name);
        fflush(fs);
        return;
    }

    if (end > entry.DIR_FileSize)
        entry.DIR_FileSize = (unsigned int)end;
    write_directory_entry(fs, entry_offset, &entry);
    fflush(fs);
    file->offset = (unsigned int)end;
}

// fix .. after a move
static void update_dotdot(FILE *fs, BPB *bpb, unsigned int dir, unsigned int new_parent) {
    DirEntry dotdot;
    long offset;
    if (!find_dir_entry(fs, bpb, dir, "..", &dotdot, &offset))
        return;
    set_entry_cluster(&dotdot, new_parent == bpb->BPB_RootClus ? 0 : new_parent);
    write_directory_entry(fs, offset, &dotdot);
}

// move into a directory
static void move_into_dir(FILE *fs, BPB *bpb, DirEntry *src, long src_offset,
                          const char *src_name, const DirEntry *dest, const char *dest_name) {
    unsigned int target = entry_cluster(dest);
    if (target == 0) // .. to root is cluster 0
        target = bpb->BPB_RootClus;

    if ((src->DIR_Attr & UP_ATTR_DIRECTORY) && target == entry_cluster(src)) {
        fprintf(stderr, "Error: cannot move '%s' into itself\n", src_name);
        return;
    }
    if (target == (unsigned int)cwd_cluster) {
        fprintf(stderr, "Error: '%s' is already in that directory\n", src_name);
        return;
    }

    long slot;
    unsigned int last;
    int lookup = find_parent_slot(fs, bpb, target, src->DIR_Name, &slot, &last);
    if (lookup == 1) {
        fprintf(stderr, "Error: '%s' already exists in '%s'\n", src_name, dest_name);
        return;
    }
    if (lookup < 0) {
        fprintf(stderr, "Error: failed to scan '%s'\n", dest_name);
        return;
    }

    // dir full, add a cluster
    if (slot < 0) {
        int extra = find_next_free_cluster(fs, bpb);
        if (extra < 0 || write_fat_entry(fs, bpb, (unsigned int)extra, UP_FAT_EOC) != 0 ||
            zero_cluster(fs, bpb, (unsigned int)extra) != 0 ||
            write_fat_entry(fs, bpb, last, (unsigned int)extra) != 0) {
            fprintf(stderr, "Error: failed to extend '%s'\n", dest_name);
            return;
        }
        slot = cluster_offset(bpb, (unsigned int)extra);
    }

    // add new entry, delete old
    write_directory_entry(fs, slot, src);
    unsigned char deleted = UP_ENTRY_FREE;
    fseek(fs, src_offset, SEEK_SET);
    fwrite(&deleted, 1, 1, fs);

    if (src->DIR_Attr & UP_ATTR_DIRECTORY)
        update_dotdot(fs, bpb, entry_cluster(src), target);
    fflush(fs);
}

// move or rename
void cmd_mv(tokenlist *tokens, FILE *fs, BPB *bpb) {
    DirEntry src, dest;
    long src_offset;
    unsigned int cwd = (unsigned int)cwd_cluster;

    if (tokens->size != 3) {
        fprintf(stderr, "Error: usage: mv [FILENAME/DIRNAME] [NEW_FILENAME/DIRECTORY]\n");
        return;
    }
    const char *src_name = tokens->items[1];
    const char *dest_name = tokens->items[2];

    if (strcmp(src_name, ".") == 0 || strcmp(src_name, "..") == 0) {
        fprintf(stderr, "Error: cannot move '%s'\n", src_name);
        return;
    }
    if (!find_dir_entry(fs, bpb, cwd, src_name, &src, &src_offset)) {
        fprintf(stderr, "Error: '%s' does not exist\n", src_name);
        return;
    }

    // must be closed
    if (!(src.DIR_Attr & UP_ATTR_DIRECTORY) && find_open_file(src_name, cwd) != NULL) {
        fprintf(stderr, "Error: '%s' is open; close it before moving\n", src_name);
        return;
    }
    if ((src.DIR_Attr & UP_ATTR_DIRECTORY) && has_open_file_in_dir(entry_cluster(&src))) {
        fprintf(stderr, "Error: '%s' has open files; close them before moving\n", src_name);
        return;
    }

    if (find_dir_entry(fs, bpb, cwd, dest_name, &dest, NULL)) {
        if (!(dest.DIR_Attr & UP_ATTR_DIRECTORY)) {
            fprintf(stderr, "Error: '%s' is a file\n", dest_name);
            return;
        }
        move_into_dir(fs, bpb, &src, src_offset, src_name, &dest, dest_name);
        return;
    }

    // rename
    char new_name[11];
    if (format_short_name(dest_name, new_name) != 0) {
        fprintf(stderr, "Error: '%s' is not a valid name\n", dest_name);
        return;
    }
    memcpy(src.DIR_Name, new_name, 11);
    write_directory_entry(fs, src_offset, &src);
    fflush(fs);
}
