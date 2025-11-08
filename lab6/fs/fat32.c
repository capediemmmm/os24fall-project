#include "fat32.h"
#include "printk.h"
#include "virtio.h"
#include "string.h"
#include "mbr.h"
#include "mm.h"

#define ERROR_LSEEK -5
struct fat32_bpb fat32_header;
struct fat32_volume fat32_volume;

uint8_t fat32_buf[VIRTIO_BLK_SECTOR_SIZE];
uint8_t fat32_table_buf[VIRTIO_BLK_SECTOR_SIZE];

uint64_t cluster_to_sector(uint64_t cluster) {
    return (cluster - 2) * fat32_volume.sec_per_cluster + fat32_volume.first_data_sec;
}

uint32_t next_cluster(uint64_t cluster) {
    uint64_t fat_offset = cluster * 4;
    uint64_t fat_sector = fat32_volume.first_fat_sec + fat_offset / VIRTIO_BLK_SECTOR_SIZE;
    virtio_blk_read_sector(fat_sector, fat32_table_buf);
    int index_in_sector = fat_offset % (VIRTIO_BLK_SECTOR_SIZE / sizeof(uint32_t));
    return *(uint32_t*)(fat32_table_buf + index_in_sector);
}

void fat32_init(uint64_t lba, uint64_t size) {
    virtio_blk_read_sector(lba, (void*)&fat32_header);
    fat32_volume.first_fat_sec = lba + fat32_header.rsvd_sec_cnt;
    fat32_volume.sec_per_cluster = fat32_header.sec_per_clus/* to calculate */;
    fat32_volume.first_data_sec = fat32_volume.first_fat_sec + (fat32_header.num_fats * fat32_header.fat_sz32);
    fat32_volume.fat_sz = fat32_header.fat_sz32/* to calculate */;
    // printk("fat_sz16: %hu\n", fat32_header.fat_sz16);
    // printk("fat_sz32: %u\n", fat32_header.fat_sz32);
    // 定义缓冲区用于存储读取的扇区数据
    uint8_t fat32_buf[VIRTIO_BLK_SECTOR_SIZE];

    // 从第一个 FAT 扇区读取数据到 fat32_buf
    virtio_blk_read_sector(fat32_volume.first_fat_sec, fat32_buf);

    // 检查前四个字节是否为 F8 FF FF 0F
    uint32_t first_four_bytes = *(uint32_t*)fat32_buf;  
    // printk("First four bytes: 0x%lx\n", first_four_bytes);  // 小端序，读取到的是 0x0ffffff8

    if (first_four_bytes == 0x0FFFFFF8) {
        printk("FAT 表签名正确。\n");
    } else {
        printk("FAT 表签名不匹配。\n");
    }
}

int is_fat32(uint64_t lba) {
    virtio_blk_read_sector(lba, (void*)&fat32_header);
    if (fat32_header.boot_sector_signature != 0xaa55) {
        return 0;
    }
    return 1;
}

int next_slash(const char* path) {  // util function to be used in fat32_open_file
    int i = 0;
    while (path[i] != '\0' && path[i] != '/') {
        i++;
    }
    if (path[i] == '\0') {
        return -1;
    }
    return i;
}

void to_upper_case(char *str) {     // util function to be used in fat32_open_file
    for (int i = 0; str[i] != '\0'; i++) {
        if (str[i] >= 'a' && str[i] <= 'z') {
            str[i] -= 32;
        }
    }
}

struct fat32_file fat32_open_file(const char *path) {
    struct fat32_file file;
    /* todo: open the file according to path */
    // 解析文件名
    // 查找第一个斜杠 '/'
    int first_slash = next_slash(path);
    if (first_slash == -1 || path[first_slash] != '/') {
        printk("Invalid path format: %s\n", path);
        return file; // 返回空文件结构
    }

    // 查找第二个斜杠 '/' 从第一个斜杠之后开始
    int second_slash = next_slash(path + first_slash + 1);
    if (second_slash == -1) {
        printk("Path does not contain second slash: %s\n", path);
        return file; // 返回空文件结构
    }
    second_slash += first_slash + 1; // 调整为相对于 path 的位置

    // 提取第二个斜杠之后的所有字符作为文件名
    const char *filename_ptr = path + second_slash + 1;
    if (*filename_ptr == '\0') {
        printk("Empty filename in path: %s\n", path);
        return file; // 返回空文件结构
    }

    // 将文件名转换为8.3格式
    char filename[11];
    memset(filename, ' ', 11); // 用空格填充
    filename[11] = '\0';

    int len = strlen(filename_ptr);
    int i = 0, j = 0;

    // 处理名称部分（最多8个字符）
    while (i < len && filename_ptr[i] != '.' && j < 8) {
        filename[j++] = filename_ptr[i++];
    }

    // 如果有扩展名，处理扩展名部分（最多3个字符）
    if (filename_ptr[i] == '.') {
        i++; // 跳过 '.'
        j = 8;
        while (i < len && j < 11) {
            filename[j++] = filename_ptr[i++];
        }
    }
    // 转为大写
    to_upper_case(filename);

    // 从根目录开始遍历
    uint32_t cluster = fat32_header.root_clus;
    uint8_t sector_buffer[VIRTIO_BLK_SECTOR_SIZE];

    while (1) {
        uint64_t sector = cluster_to_sector(cluster);
        // 遍历簇中的每个扇区
        for (int sec = 0; sec < fat32_volume.sec_per_cluster; sec++) {
            virtio_blk_read_sector(sector + sec, sector_buffer);
            struct fat32_dir_entry* dir_entry = (struct fat32_dir_entry*)sector_buffer;
            // 一个扇区包含多个目录项
            for (int idx = 0; idx < VIRTIO_BLK_SECTOR_SIZE / sizeof(struct fat32_dir_entry); idx++, dir_entry++) {
                if (dir_entry->name[0] == 0x00) {
                    // 目录已到末尾
                    goto not_found;
                }
                if (dir_entry->name[0] == 0xE5) {
                    // 被删除的目录项，跳过
                    continue;
                }
                if (dir_entry->attr == 0x0F) {
                    // 长文件名项，跳过
                    continue;
                }
                // 构建目录项的完整文件名
                char dir_filename[11];
                printk("dir_entry name: %s\n", dir_entry->name);
                printk("filename: %s\n", filename);
                // printk("dir_entry ext: %s\n", dir_entry->ext);
                memcpy(dir_filename, dir_entry->name, 8);
                memcpy(dir_filename + 8, dir_entry->ext, 3);
                // 比较文件名
                if (memcmp(dir_filename, filename, 11) == 0) {
                    // 找到文件，填充文件结构
                    file.cluster = (dir_entry->starthi << 16) | dir_entry->startlow;
                    file.dir.cluster = cluster;
                    file.dir.index = idx;
                    return file;
                } 
            }
        }
        // 获取下一个簇
        uint32_t next = next_cluster(cluster);
        if (next >= 0x0FFFFFF8) {
            // 已到达目录末尾
            break;
        } else {
            cluster = next;
        }
    }
not_found:
    // 未找到文件，返回无效的文件结构
    file.cluster = 0;
    file.dir.cluster = 0;
    file.dir.index = 0;
    return file;
}

int64_t fat32_lseek(struct file* file, int64_t offset, uint64_t whence) {
    int64_t new_offset = 0;
    uint32_t file_size;

    // 获取目录项以获取文件大小
    uint32_t dir_cluster = file->fat32_file.dir.cluster;
    uint32_t dir_index = file->fat32_file.dir.index;
    uint8_t sector_buffer[VIRTIO_BLK_SECTOR_SIZE];
    struct fat32_dir_entry dir_entry;

    // 计算目录项所在的扇区
    int entries_per_sector = VIRTIO_BLK_SECTOR_SIZE / sizeof(struct fat32_dir_entry);
    uint32_t sector_offset = dir_index / entries_per_sector;
    uint32_t entry_offset = dir_index % entries_per_sector;
    uint64_t dir_sector = cluster_to_sector(dir_cluster) + sector_offset;

    // 读取包含目录项的扇区
    virtio_blk_read_sector(dir_sector, sector_buffer);
    struct fat32_dir_entry* entries = (struct fat32_dir_entry*)sector_buffer;
    dir_entry = entries[entry_offset];

    file_size = dir_entry.size;

    // 根据 whence 计算新的偏移量
    if (whence == SEEK_SET) {
        new_offset = offset;
    } else if (whence == SEEK_CUR) {
        new_offset = file->cfo + offset;
    } else if (whence == SEEK_END) {
        new_offset = file_size + offset;
    } else {
        printk("fat32_lseek: invalid whence\n");
        return ERROR_LSEEK;
    }

    // 检查新的偏移量是否有效
    if (new_offset < 0 || new_offset > file_size) {
        printk("fat32_lseek: invalid offset\n");
        return ERROR_LSEEK;
    }

    // 更新文件偏移量
    file->cfo = new_offset;
    return file->cfo;
}

uint64_t fat32_table_sector_of_cluster(uint32_t cluster) {
    return fat32_volume.first_fat_sec + cluster / (VIRTIO_BLK_SECTOR_SIZE / sizeof(uint32_t));
}

int64_t fat32_read(struct file* file, void* buf, uint64_t len) {
    /* todo: read content to buf, and return read length */
    // 获取目录项以读取文件大小
    uint32_t dir_cluster = file->fat32_file.dir.cluster;
    uint32_t dir_index = file->fat32_file.dir.index;
    uint8_t sector_buffer[VIRTIO_BLK_SECTOR_SIZE];
    struct fat32_dir_entry dir_entry;

    // 计算目录项所在的扇区
    int entries_per_sector = VIRTIO_BLK_SECTOR_SIZE / sizeof(struct fat32_dir_entry);
    uint32_t sector_offset = dir_index / entries_per_sector;
    uint32_t entry_offset = dir_index % entries_per_sector;
    uint64_t dir_sector = cluster_to_sector(dir_cluster) + sector_offset;

    // 读取包含目录项的扇区
    virtio_blk_read_sector(dir_sector, sector_buffer);
    struct fat32_dir_entry* entries = (struct fat32_dir_entry*)sector_buffer;
    dir_entry = entries[entry_offset];

    uint32_t file_size = dir_entry.size;

    // 检查文件偏移量是否已到末尾
    if (file->cfo >= file_size) {
        return 0; // 已到文件末尾
    }

    // 计算实际要读取的字节数
    uint64_t bytes_to_read = len;
    if (file->cfo + bytes_to_read > file_size) {
        bytes_to_read = file_size - file->cfo;
    }

    uint64_t total_read = 0;
    uint8_t* buffer = (uint8_t*)buf;
    uint64_t current_offset = file->cfo;
    uint32_t current_cluster = file->fat32_file.cluster;

    while (bytes_to_read > 0) {
        // 计算当前偏移所在的簇偏移量
        uint64_t cluster_size = fat32_volume.sec_per_cluster * VIRTIO_BLK_SECTOR_SIZE;
        uint32_t cluster_index = current_offset / cluster_size;
        uint32_t offset_within_cluster = current_offset % cluster_size;

        // 遍历簇链以找到目标簇
        uint32_t traversed_cluster = 0;
        uint32_t temp_cluster = file->fat32_file.cluster;
        while (traversed_cluster < cluster_index) {
            temp_cluster = next_cluster(temp_cluster);
            if (temp_cluster >= 0x0FFFFFF8) {
                // 簇链结束，但尚未达到目标簇
                return total_read;
            }
            traversed_cluster++;
        }

        current_cluster = temp_cluster;

        // 计算当前簇对应的扇区号
        uint64_t sector_number = cluster_to_sector(current_cluster);
        uint8_t sector_buf[VIRTIO_BLK_SECTOR_SIZE];

        // 计算在簇内的扇区和偏移
        uint32_t sector_cluster = offset_within_cluster / VIRTIO_BLK_SECTOR_SIZE;
        uint32_t offset_within_sector = offset_within_cluster % VIRTIO_BLK_SECTOR_SIZE;

        // 读取目标扇区
        virtio_blk_read_sector(sector_number + sector_cluster, sector_buf);

        // 计算本次读取的字节数
        uint64_t bytes_available_in_sector = VIRTIO_BLK_SECTOR_SIZE - offset_within_sector;
        uint64_t bytes_remaining = bytes_to_read;
        uint64_t bytes_to_copy = (bytes_available_in_sector < bytes_remaining) ? bytes_available_in_sector : bytes_remaining;

        // 复制数据到用户缓冲区
        memcpy(buffer + total_read, sector_buf + offset_within_sector, bytes_to_copy);

        // 更新读取参数
        total_read += bytes_to_copy;
        current_offset += bytes_to_copy;
        bytes_to_read -= bytes_to_copy;
    }

    // 更新文件偏移量
    file->cfo += total_read;

    return total_read;
}

void set_next_cluster(uint32_t cluster, uint32_t next_cluster) {
    // 设置指定簇的下一个簇号为 next_cluster
    set_fat_entry(cluster, next_cluster);
}

void set_fat_entry(uint32_t cluster, uint32_t value) {
    // 计算 FAT 表中对应的偏移量
    uint64_t fat_offset = cluster * 4;
    uint64_t fat_sector = fat32_volume.first_fat_sec + (fat_offset / VIRTIO_BLK_SECTOR_SIZE);
    virtio_blk_read_sector(fat_sector, fat32_table_buf);

    // 计算在扇区内的索引
    int index_in_sector = (fat_offset % VIRTIO_BLK_SECTOR_SIZE) / sizeof(uint32_t);

    // 更新 FAT 表项
    ((uint32_t *)fat32_table_buf)[index_in_sector] = value;

    // 将修改后的 FAT 扇区写回磁盘
    virtio_blk_write_sector(fat_sector, fat32_table_buf);
}

int64_t fat32_write(struct file* file, const void* buf, uint64_t len) {
    /* todo: fat32_write */
    // 获取目录项以读取文件大小
    uint32_t dir_cluster = file->fat32_file.dir.cluster;
    uint32_t dir_index = file->fat32_file.dir.index;
    uint8_t sector_buffer[VIRTIO_BLK_SECTOR_SIZE];
    struct fat32_dir_entry dir_entry;

    // 计算目录项所在的扇区
    int entries_per_sector = VIRTIO_BLK_SECTOR_SIZE / sizeof(struct fat32_dir_entry);
    uint32_t sector_offset = dir_index / entries_per_sector;
    uint32_t entry_offset = dir_index % entries_per_sector;
    uint64_t dir_sector = cluster_to_sector(dir_cluster) + sector_offset;

    // 读取包含目录项的扇区
    virtio_blk_read_sector(dir_sector, sector_buffer);
    struct fat32_dir_entry* entries = (struct fat32_dir_entry*)sector_buffer;
    dir_entry = entries[entry_offset];

    uint32_t file_size = dir_entry.size;

    // 确保写入不会超出文件大小
    if (file->cfo + len > file_size) {
        printk("Write exceeds file size\n");
        return -1;
    }

    uint64_t total_written = 0;
    const uint8_t* buffer = (const uint8_t*)buf;
    uint64_t current_offset = file->cfo;
    uint32_t current_cluster = file->fat32_file.cluster;
    uint64_t cluster_size = fat32_volume.sec_per_cluster * VIRTIO_BLK_SECTOR_SIZE;

    // 根据偏移量找到起始簇
    uint32_t cluster_index = current_offset / cluster_size;
    for (uint32_t i = 0; i < cluster_index; i++) {
        current_cluster = next_cluster(current_cluster);
        if (current_cluster >= 0x0FFFFFF8 || current_cluster == 0) {
            printk("Invalid cluster chain\n");
            return -1;
        }
    }

    while (len > 0) {
        uint64_t offset_within_cluster = current_offset % cluster_size;

        // 计算在簇内的扇区和偏移
        uint32_t sector_offset_within_cluster = offset_within_cluster / VIRTIO_BLK_SECTOR_SIZE;
        uint32_t offset_within_sector = offset_within_cluster % VIRTIO_BLK_SECTOR_SIZE;

        // 计算当前簇对应的扇区号
        uint64_t sector_number = cluster_to_sector(current_cluster) + sector_offset_within_cluster;

        // 读取扇区
        virtio_blk_read_sector(sector_number, sector_buffer);

        // 计算本次可以写入的字节数
        uint64_t bytes_available_in_sector = VIRTIO_BLK_SECTOR_SIZE - offset_within_sector;
        uint64_t bytes_to_write = (bytes_available_in_sector < len) ? bytes_available_in_sector : len;

        // 将数据写入扇区缓冲区
        memcpy(sector_buffer + offset_within_sector, buffer + total_written, bytes_to_write);

        // 将修改后的扇区写回磁盘
        virtio_blk_write_sector(sector_number, sector_buffer);

        // 更新参数
        total_written += bytes_to_write;
        current_offset += bytes_to_write;
        len -= bytes_to_write;

        // 如果扇区内已写满，移动到下一个扇区
        if (offset_within_sector + bytes_to_write >= VIRTIO_BLK_SECTOR_SIZE) {
            sector_offset_within_cluster++;
            offset_within_sector = 0;

            // 如果簇内扇区已遍历完，移动到下一个簇
            if (sector_offset_within_cluster >= fat32_volume.sec_per_cluster) {
                current_cluster = next_cluster(current_cluster);
                if (current_cluster >= 0x0FFFFFF8 || current_cluster == 0) {
                    printk("Invalid cluster chain during write\n");
                    return -1;
                }
                sector_offset_within_cluster = 0;
            }
        }
    }

    // 更新文件偏移量
    file->cfo += total_written;

    return total_written;
}