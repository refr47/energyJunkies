#include "mqtt.h"

#ifdef FEATURE_MQTT
#include "mqttService.h"

bool mqtt_init() { return mqttService().init(); }
bool mqtt_loop() { return mqttService().tick(); }
uint32_t mqtt_appliedRevision() { return mqttService().appliedRevision(); }
uint32_t mqtt_connectionCount() { return mqttService().connectionCount(); }

bool mqtt_register_receiver(const char *const *topics, unsigned count, void *context,
                            MqttMessageHandler onMessage, MqttConnectionHandler onConnection)
{
    static bool registered = false;
    if (registered) return false;
    registered = mqttService().registerReceiver(topics, count, context, onMessage, onConnection);
    return registered;
}

bool mqtt_register_load_receiver(const char *const *topics, unsigned count, void *context,
                                 MqttMessageHandler onMessage, MqttConnectionHandler onConnection)
{
    static bool registered = false;
    if (registered) return false;
    registered = mqttService().registerReceiver(topics, count, context, onMessage, onConnection);
    return registered;
}

bool mqtt_publish_retained(const char *topic, const char *payload)
{
    return mqttService().enqueue(topic, payload, true);
}

bool mqtt_publish(const char *topic, const char *payload)
{
    return mqttService().enqueue(topic, payload, false);
}

void mqtt_publish_en(int pwm, double availableWatt)
{
    char value[48];
    snprintf(value, sizeof(value), "%d", pwm);
    mqtt_publish("energy/pwm", value);
    snprintf(value, sizeof(value), "%.2f", availableWatt);
    mqtt_publish("energy/available", value);
}

void mqtt_publish_alarm_temp(int a, int b)
{
    char value[32];
    snprintf(value, sizeof(value), "%d", a);
    mqtt_publish("alarm/sensor/s1", value);
    snprintf(value, sizeof(value), "%d", b);
    mqtt_publish("alarm/sensor/s2", value);
}

void mqtt_publish_modbus_reconnect(const char *ip)
{
    mqtt_publish("modbus/connection/reconnect", ip);
}

void mqtt_publish_modbus_wrong_production_val(double value)
{
    char payload[48];
    snprintf(payload, sizeof(payload), "%.2f", value);
    mqtt_publish("modbus/error/currentProduction", payload);
}

void mqtt_publish_log(char token, const char *message)
{
    const char *topic = token == 'W' ? "log/logw" : token == 'E' ? "log/loge" :
                        token == 'D' ? "log/logd" : "log/logi";
    mqtt_publish(topic, message);
}
#else
void mqtt_publish_log(char, const char *) {}
#endif
