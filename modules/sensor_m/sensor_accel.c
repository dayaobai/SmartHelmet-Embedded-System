#include "sensor_accel.h"
#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/input.h>
#include <dirent.h>
#include <string.h>

#define GSENSOR_IOCTL_MAGIC     'a'
#define GSENSOR_IOCTL_CLOSE     _IO(GSENSOR_IOCTL_MAGIC, 0x02)
#define GSENSOR_IOCTL_START     _IO(GSENSOR_IOCTL_MAGIC, 0x03)

static int gsensor_fd = -1;
static int misc_fd = -1;
static int x_off = 0, y_off = 0, z_off = 0;
static int accel_x = 0, accel_y = 0, accel_z = 0;


void accel_init(){
    char buf[64] = {0};
    DIR *dir = NULL;
    struct dirent *de = NULL;

    printf(">>> 加速度计校准 <<<\n");
    sleep(1);

    // 校准传感器
    int fd = open("/sys/class/sensor_class/accel_calibration", O_RDWR);
    if (fd < 0) {
        perror("打开accel_calibration失败");
        exit(1);
    }
    if (write(fd, "1", 1) != 1) {
        perror("加速度计校准失败");
        close(fd);
        exit(1);
    }
    usleep(100 * 1000);
    printf(">>> 校准完成 <<<\n");

    // 读取校准偏移值
    if (read(fd, buf, sizeof(buf)) < 18) {
        printf("读取校准值失败!\n");
        close(fd);
        exit(1);
    }
    close(fd);
    usleep(100 * 1000);

    x_off = atoi(&buf[18]);
    y_off = atoi(strchr(buf, ',') + 2);
    z_off = atoi(strrchr(buf, ',') + 2);
    printf("offset: [%d, %d, %d]\n", x_off, y_off, z_off);

    // 打开 daemon 设备
    misc_fd = open("/dev/mma8452_daemon", O_RDWR);
    if (misc_fd < 0) {
        perror("打开加速度计设备失败");
        exit(1);
    }

    // 打开 input event 设备
    dir = opendir("/dev/input");
    if (!dir) {
        perror("打开 /dev/input 失败");
        exit(1);
    }

    while ((de = readdir(dir))) {
        if (strncmp(de->d_name, "event", 5) != 0) continue;

        int fd_temp = openat(dirfd(dir), de->d_name, O_RDONLY);
        if (fd_temp < 0) continue;

        if (ioctl(fd_temp, EVIOCGNAME(sizeof(buf) - 1), buf) < 1) {
            close(fd_temp);
            continue;
        }

        if (strcmp(buf, "gsensor") == 0) {
            gsensor_fd = fd_temp;
            break;
        }

        close(fd_temp);
    }
    closedir(dir);

    if (gsensor_fd < 0) {
        fprintf(stderr, "未找到 gsensor 设备节点\n");
        exit(1);
    }

    // 启动传感器
    if (ioctl(misc_fd, GSENSOR_IOCTL_START) < 0) {
        perror("启动传感器失败");
        exit(1);
    }

}


void accel_read(float *ax, float *ay, float *az) {
    struct input_event ev;

    while (1) {
        if (read(gsensor_fd, &ev, sizeof(ev)) != sizeof(ev)) {
            perror("读取事件失败");
            break;
        }

        if (ev.type == EV_ABS) {
            if (ev.code == ABS_X) accel_x = ev.value;
            else if (ev.code == ABS_Y) accel_y = ev.value;
            else if (ev.code == ABS_Z) accel_z = ev.value;
        } else if (ev.type == EV_SYN && ev.code == SYN_REPORT) {
            int abs_x = accel_x - x_off;
            int abs_y = accel_y - y_off;
            int abs_z = accel_z - z_off;

            if (ax) *ax = (float)abs_x / 16384.0f * 9.8f;
            if (ay) *ay = (float)abs_y / 16384.0f * 9.8f;
            if (az) *az = (float)abs_z / 16384.0f * 9.8f;
            break;
        }
    }
}

int accel_run(void)
{
    struct input_event ev = {0};
    DIR *dir = NULL;
    int accel_x = 0, accel_y = 0, accel_z = 0;
    int abs_x, abs_y, abs_z;
    int fd = -1;
    int misc_fd = -1;
    int ret = -1;
    char buf[64] = {0};

    printf(">>> 加速度计校准 <<<\n");
    sleep(1);

    fd = open("/sys/class/sensor_class/accel_calibration", O_RDWR);
    if (fd < 0) {
        perror("打开accel_calibration失败");
        return -1;
    }
    ret = write(fd, "1", 1);
    if (ret != 1) {
        perror("加速度计校准失败");
        close(fd);
        return -1;
    }
    usleep(100 * 1000);
    printf(">>> 校准完成 <<<\n");

    ret = read(fd, buf, sizeof(buf));
    close(fd);
    if (ret < 18) {
        printf("读取校准值失败!\n");
        return -1;
    }
    usleep(100 * 1000);

    int x_off = atoi(&buf[18]);
    int y_off = atoi(strchr(buf, ',') + 2);
    int z_off = atoi(strrchr(buf, ',') + 2);
    printf("offset: [%d, %d, %d]\n", x_off, y_off, z_off);

    misc_fd = open("/dev/mma8452_daemon", O_RDWR);
    if (misc_fd < 0) {
        perror("打开加速度计设备失败");
        return -1;
    }

    dir = opendir("/dev/input");
    if (!dir) goto err_out2;

    struct dirent *de = NULL;
    while ((de = readdir(dir))) {
        if (strncmp(de->d_name, "event", 5)) continue;

        fd = openat(dirfd(dir), de->d_name, O_RDONLY);
        if (fd < 0) continue;

        if (ioctl(fd, EVIOCGNAME(sizeof(buf) - 1), buf) < 1)
            buf[0] = '\0';

        if (!strcmp(buf, "gsensor")) {
            closedir(dir);
            goto start_read;
        }
        close(fd);
    }
    closedir(dir);
    goto err_out2;

start_read:
    if (ioctl(misc_fd, GSENSOR_IOCTL_START) < 0) {
        perror("启动传感器失败");
        goto err_out2;
    }

    for (;;) {
        if (read(fd, &ev, sizeof(ev)) != sizeof(ev)) {
            printf("读取失败！\n");
            goto err_out4;
        }

        if (ev.type == EV_ABS) {
            if (ev.code == ABS_X) accel_x = ev.value;
            else if (ev.code == ABS_Y) accel_y = ev.value;
            else if (ev.code == ABS_Z) accel_z = ev.value;
        } else if (ev.type == EV_SYN && ev.code == SYN_REPORT) {
            abs_x = accel_x - x_off;
            abs_y = accel_y - y_off;
            abs_z = accel_z - z_off;
            printf("ACCEL: %f\t%f\t%f\n", (float)abs_x / 16384.0 * 9.8, (float)abs_y / 16384.0 * 9.8, (float)abs_z / 16384.0 * 9.8);
        }

        usleep(50 * 100);
    }

err_out4:
    ioctl(misc_fd, GSENSOR_IOCTL_CLOSE);
    close(fd);
err_out2:
    close(misc_fd);
    return -1;
}
