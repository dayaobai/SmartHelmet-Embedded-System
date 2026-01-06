#include "led.h"
#include "unistd.h"
#include "sys/types.h"
#include "sys/stat.h"
#include "fcntl.h"
#include "stdlib.h"
#include "string.h"



int led_control(const char *filename, int led_state) {
    int fd, retvalue;
    unsigned char databuf[1];

    // 打开led驱动
    fd = open(filename, O_RDWR);
    if (fd < 0) {
        printf("file %s open failed!\r\n", filename);
        return -1;
    }

    databuf[0] = led_state;  // 要执行的操作：打开或关闭

    // 向/dev/led文件写入数据
    retvalue = write(fd, databuf, sizeof(databuf));
    if (retvalue < 0) {
        printf("LED Control Failed!\r\n");
        close(fd);
        return -1;
    }

    retvalue = close(fd);  // 关闭文件
    if (retvalue < 0) {
        printf("file %s close failed!\r\n", filename);
        return -1;
    }

    return 0;
}

/*
 * @description: main主程序
 * @param - argc: argv数组元素个数
 * @param - argv: 具体参数
 * @return: 0 成功;其他 失败
 */
int main(int argc, char *argv[]) {
    if (argc != 3) {
        printf("Error Usage!\r\n");
        return -1;
    }

    const char *filename = argv[1];
    int led_state = atoi(argv[2]);  // 要执行的操作：打开或关闭

    // 控制LED
    if (led_control(filename, led_state) != 0) {
        return -1;
    }

    return 0;
}
