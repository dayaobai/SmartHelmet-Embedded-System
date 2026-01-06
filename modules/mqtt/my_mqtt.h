#ifndef MY_MQTT_H
#define MY_MQTT_H

#include <MQTTClient.h>

// MQTT 配置宏定义
#define ADDRESS     "tcp://2010d3669c.st1.iotda-device.cn-north-4.myhuaweicloud.com:1883"
#define CLIENTID    "6871c2e932771f177b4b3c68_QWERTYUIOP_0_0_2025071202"
#define USERNAME    "6871c2e932771f177b4b3c68_QWERTYUIOP"
#define PASSWORD    "d92d17f6e066cf6d153f4ce05d2d001009a1390e16cc2c91ad72f1986b406c49"
#define TOPIC       "6871c2e932771f177b4b3c68/user/posture"
#define QOS         1
#define TIMEOUT     10000L
#define WILL_TOPIC  "test001"

#define LED_TOPIC   "dt_mqtt/led"
#define TEMP_TOPIC  "dt_mqtt/temperature"
#define THREAD_NUM  3

typedef struct {
    int thread_id;
    const char *msg_prefix;
} thread_param_t;

extern MQTTClient client;

int mqtt_init_and_connect(void);
void mqtt_subscribe(const char *topic);
void mqtt_publish_json(const char *topic, const char *json_payload);
void mqtt_disconnect();

void *publish_thread(void *arg);

#endif // MY_MQTT_H
