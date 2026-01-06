#include "my_mqtt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>

// MQTT 客户端句柄（全局）
MQTTClient client;

/**
 * @brief 消息接收回调函数
 * @param context 用户上下文（未使用）
 * @param topicName 收到的主题名
 * @param topicLen 主题名长度（未使用）
 * @param message 收到的消息结构体
 * @return 返回1表示处理完成
 */
static int msgarrvd(void *context, char *topicName, int topicLen, MQTTClient_message *message) {
    printf("📩 收到消息:\n");
    printf("Topic: %s\n", topicName);
    printf("Payload: %.*s\n", message->payloadlen, (char *)message->payload);

    // 释放接收到的消息资源
    MQTTClient_freeMessage(&message);
    MQTTClient_free(topicName);

    return 1;
}

/**
 * @brief 连接丢失回调函数
 * @param context 用户上下文（未使用）
 * @param cause 连接断开的原因
 */
static void connlost(void *context, char *cause) {
    printf("\n❌ 连接丢失: %s\n", cause);
}

/**
 * @brief 初始化 MQTT 客户端，并连接到 MQTT Broker
 */
int mqtt_init_and_connect(void) {
    int rc;

    // 初始化连接参数与遗嘱消息结构体
    MQTTClient_connectOptions conn_opts = MQTTClient_connectOptions_initializer;
    MQTTClient_willOptions will_opts = MQTTClient_willOptions_initializer;

    // 创建客户端（不使用持久化）
    MQTTClient_create(&client, ADDRESS, CLIENTID, MQTTCLIENT_PERSISTENCE_NONE, NULL);

    // 设置回调函数：连接断开、收到消息
    if ((rc = MQTTClient_setCallbacks(client, NULL, connlost, msgarrvd, NULL)) != MQTTCLIENT_SUCCESS) {
        printf("Failed to set callbacks, return code %d\n", rc);
        return -1;
    }

    // 设置遗嘱选项（客户端异常断开时，服务器发布该消息）
    will_opts.topicName = WILL_TOPIC;
    will_opts.message = "Unexpected disconnection";
    will_opts.retained = 1; // 保留遗嘱消息
    will_opts.qos = 0;

    // 设置连接选项
    conn_opts.will = &will_opts;
    conn_opts.keepAliveInterval = 30;     // 心跳间隔（秒）
    conn_opts.cleansession = 1;           // 建立新会话
    conn_opts.username = USERNAME;        // 登录用户名
    conn_opts.password = PASSWORD;        // 登录密码

    // 发起连接
    if ((rc = MQTTClient_connect(client, &conn_opts)) != MQTTCLIENT_SUCCESS) {
        printf("Failed to connect, return code %d\n", rc);
        return -1;
    }

    printf("✅ Connected to MQTT broker successfully!\n");
    return 0;
}

/**
 * @brief 订阅指定主题
 * @param topic 要订阅的主题字符串
 */
void mqtt_subscribe(const char *topic) {
    int rc = MQTTClient_subscribe(client, topic, QOS);
    if (rc != MQTTCLIENT_SUCCESS) {
        printf("❌ 订阅失败，code = %d\n", rc);
    } else {
        printf("✅ 成功订阅主题: %s\n", topic);
    }
}

/**
 * @brief 向指定主题发布 JSON 格式的数据
 * @param topic 发布的主题
 * @param json_payload JSON 字符串内容
 */
void mqtt_publish_json(const char *topic, const char *json_payload) {
    // 初始化消息结构体
    MQTTClient_message pubmsg = MQTTClient_message_initializer;
    pubmsg.payload = (void *)json_payload;
    pubmsg.payloadlen = (int)strlen(json_payload);
    pubmsg.qos = QOS;
    pubmsg.retained = 0;

    // 发布消息
    int rc = MQTTClient_publishMessage(client, topic, &pubmsg, NULL);
    if (rc != MQTTCLIENT_SUCCESS) {
        printf("❌ 发布失败，code = %d\n", rc);
    } else {
        printf("✅ 发布成功，Topic: %s\n", topic);
    }
}

/**
 * @brief 断开 MQTT 连接并释放资源
 */
void mqtt_disconnect() {
    MQTTClient_disconnect(client, 10000); // 优雅断开，等待10秒
    MQTTClient_destroy(&client);         // 释放客户端资源
}

/**
 * @brief 线程函数：周期性发布消息
 * @param arg 线程参数（包含线程编号与消息前缀）
 */
void *publish_thread(void *arg) {
    thread_param_t *param = (thread_param_t *)arg;
    int count = 0;

    while (1) {
        char message[128];
        snprintf(message, sizeof(message), "%s message %d", param->msg_prefix, count++);

        MQTTClient_message pubmsg = MQTTClient_message_initializer;
        pubmsg.payload = message;
        pubmsg.payloadlen = (int)strlen(message);
        pubmsg.qos = QOS;
        pubmsg.retained = 0;

        MQTTClient_deliveryToken token;

        // 发布消息
        int rc = MQTTClient_publishMessage(client, TOPIC, &pubmsg, &token);
        if (rc != MQTTCLIENT_SUCCESS) {
            printf("Thread %d: Failed to publish message, rc=%d\n", param->thread_id, rc);
            break;
        }

        // 等待发送完成
        MQTTClient_waitForCompletion(client, token, TIMEOUT);
        printf("Thread %d published: %s\n", param->thread_id, message);

        sleep(1); // 每秒发一次
    }

    pthread_exit(NULL);
}
