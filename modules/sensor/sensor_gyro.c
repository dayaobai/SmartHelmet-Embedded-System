#include "sensor_gyro.h"
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <string.h>
#include <sys/ioctl.h>
#include <linux/input.h>

#define L3G4200D_IOCTL_BASE        77
#define L3G4200D_IOCTL_SET_ENABLE  _IOW(L3G4200D_IOCTL_BASE, 2, int)
#define SENSOR_ON  1
#define SENSOR_OFF 0

static int gyro_fd = -1;
static int misc_fd = -1;
static int x_off = 0, y_off = 0, z_off = 0;

void gyro_init() {
    char buf[64] = {0};
    DIR *dir;
    int fd, ret;
    struct dirent *de;

    printf(">>> 角速度计校准 <<<\n");
    sleep(1);

    // 1. 进行校准
    fd = open("/sys/class/sensor_class/gyro_calibration", O_RDWR);
    if (fd < 0) {
        perror("打开 gyro_calibration 失败");
        return;
    }

    ret = write(fd, "1", 1);
    if (ret != 1) {
        perror("校准失败");
        close(fd);
        return;
    }

    usleep(100 * 1000);
    printf(">>> 校准完成 <<<\n");

    ret = read(fd, buf, sizeof(buf));
    close(fd);
    if (ret < 18) {
        printf("读取校准值失败!\n");
        return;
    }

    x_off = atoi(&buf[17]);
    y_off = atoi(strchr(buf, ',') + 2);
    z_off = atoi(strrchr(buf, ',') + 2);
    printf("offset: [%d, %d, %d]\n", x_off, y_off, z_off);

    // 2. 打开设备
    misc_fd = open("/dev/gyrosensor", O_RDWR);
    if (misc_fd < 0) {
        perror("打开角速度计设备失败");
        return;
    }

    dir = opendir("/dev/input");
    if (!dir) return;

    while ((de = readdir(dir))) {
        if (strncmp(de->d_name, "event", 5)) continue;

        fd = openat(dirfd(dir), de->d_name, O_RDONLY);
        if (fd < 0) continue;

        if (ioctl(fd, EVIOCGNAME(sizeof(buf) - 1), buf) < 1)
            buf[0] = '\0';

        if (!strcmp(buf, "gyro")) {
            gyro_fd = fd;
            closedir(dir);
            break;
        }
        close(fd);
    }

    // 启动传感器
    int flag = SENSOR_ON;
    if (gyro_fd >= 0 && misc_fd >= 0) {
        if (ioctl(misc_fd, L3G4200D_IOCTL_SET_ENABLE, &flag) < 0) {
            perror("启动传感器失败");
        }
    }
}

void gyro_read(float *gx, float *gy, float *gz) {
    struct input_event ev = {0};
    int raw_x = 0, raw_y = 0, raw_z = 0;

    if (gyro_fd < 0) {
        fprintf(stderr, "gyro_fd 未初始化，调用 gyro_init() 了吗？\n");
        return;
    }

    // 循环直到读完一帧数据
    while (1) {
        if (read(gyro_fd, &ev, sizeof(ev)) != sizeof(ev)) {
            perror("读取角速度失败");
            break;
        }

        if (ev.type == EV_ABS) {
            if (ev.code == ABS_RX) raw_x = ev.value;
            else if (ev.code == ABS_RY) raw_y = ev.value;
            else if (ev.code == ABS_RZ) raw_z = ev.value;
        } else if (ev.type == EV_SYN && ev.code == SYN_REPORT) {
            *gx = (raw_x - x_off) / 16.384;
            *gy = (raw_y - y_off) / 16.384;
            *gz = (raw_z - z_off) / 16.384;

            // 可选：打印
            // printf("GYRO: %.2f\t%.2f\t%.2f\n", *gx, *gy, *gz);
            break;
        }
    }

    usleep(50 * 1000);
}
