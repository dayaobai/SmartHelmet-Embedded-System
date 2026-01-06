// led.h
#ifndef LED_H
#define LED_H

#include "stdio.h"
#include "stdlib.h"

// LED 常量
#define LEDOFF  0
#define LEDON   1

// 函数声明
int led_control(const char *filename, int led_state);

#endif // LED_H
