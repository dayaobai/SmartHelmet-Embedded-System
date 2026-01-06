#ifndef SENEOR__SH3001_H__
#define SENSOR__SH3001_H__



typedef struct {
    float ax, ay, az;
    float gx, gy, gz;
} SH3001_Data;

void sh3001_init(void);
void sh3001_read(SH3001_Data *data);




#endif