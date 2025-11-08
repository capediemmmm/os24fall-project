#include "fs.h"
#include "vfs.h"
#include "mm.h"
#include "string.h"
#include "printk.h"
#include "fat32.h"

// 定义文件系统前缀
#define FAT32_PREFIX "/fat32/"

struct files_struct *file_init() {
    // todo: alloc pages for files_struct, and initialize stdin, stdout, stderr
    uint64_t pages = (sizeof(struct files_struct) + PGSIZE - 1) / PGSIZE;
    struct files_struct *ret = (struct files_struct *)alloc_pages(pages);
    // 初始化 stdin
    ret->fd_array[0].opened = 1;
    ret->fd_array[0].perms = FILE_READABLE;
    ret->fd_array[0].cfo = 0;
    ret->fd_array[0].lseek = NULL;
    ret->fd_array[0].write = NULL;
    ret->fd_array[0].read = stdin_read;

    // 初始化 stdout
    ret->fd_array[1].opened = 1;
    ret->fd_array[1].perms = FILE_WRITABLE;
    ret->fd_array[1].cfo = 0;
    ret->fd_array[1].lseek = NULL;
    ret->fd_array[1].write = stdout_write; 
    ret->fd_array[1].read = NULL;

    // 初始化 stderr
    ret->fd_array[2].opened = 1;
    ret->fd_array[2].perms = FILE_WRITABLE;
    ret->fd_array[2].cfo = 0;
    ret->fd_array[2].lseek = NULL;
    ret->fd_array[2].write = stderr_write; 
    ret->fd_array[2].read = NULL;
    // struct files_struct *ret = NULL;

    for (int i = 3; i < MAX_FILE_NUMBER; i++) {
        ret->fd_array[i].opened = 0;
    }
    return ret;
}

uint32_t get_fs_type(const char *filename) {
    uint32_t ret;
    if (memcmp(filename, "/fat32/", 7) == 0) {
        ret = FS_TYPE_FAT32;
    } else if (memcmp(filename, "/ext2/", 6) == 0) {
        ret = FS_TYPE_EXT2;
    } else {
        ret = -1;
    }
    return ret;
}

int32_t file_open(struct file* file, const char* path, int flags) {
    file->opened = 1;
    file->perms = flags;
    file->cfo = 0;
    file->fs_type = get_fs_type(path);
    memcpy(file->path, path, strlen(path) + 1);

    if (file->fs_type == FS_TYPE_FAT32) {
        file->lseek = fat32_lseek;
        file->write = fat32_write;
        file->read = fat32_read;
        file->fat32_file = fat32_open_file(path);
        // todo: check if fat32_file is valid (i.e. successfully opened) and return
        if (file->fat32_file.cluster == 0) {
            printk(RED "fat3_file invalid\n" CLEAR);
            return -1;
        }
    } else if (file->fs_type == FS_TYPE_EXT2) {
        printk(RED "Unsupport ext2\n" CLEAR);
        return -1;
    } else {
        printk(RED "Unknown fs type: %s\n" CLEAR, path);
        return -1;
    }

    return 0;
}

int32_t file_close(struct file *file) {
    if (file == NULL || !file->opened) {
        printk("file not opened\n");
        return ERROR_FILE_NOT_OPEN;
    }

    // 重置文件结构体
    file->opened = 0;
    file->cfo = 0;
    file->perms = 0;
    memset(&file->fat32_file, 0, sizeof(file->fat32_file));
    memset(file->path, 0, MAX_PATH_LENGTH);

    return 0;
}