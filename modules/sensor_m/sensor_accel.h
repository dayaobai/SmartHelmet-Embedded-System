#ifndef SENEOR__ACCEL_H__
#define SENSOR__ACCEL_H__


void accel_init();
void accel_read(float *ax, float *ay, float *az);


int accel_run(void);

#endif
