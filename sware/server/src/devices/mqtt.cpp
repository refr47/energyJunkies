#include "mqtt.h"

#ifdef FEATURE_MQTT
#include "mqttService.h"

bool mqtt_init() { return mqttService().init(); }
bool mqtt_loop() { return mqttService().tick(); }
uint32_t mqtt_appliedRevision() { return mqttService().appliedRevision(); }
uint32_t mqtt_connectionCount() { return mqttService().connectionCount(); }

bool mqtt_register_receiver(const MqttTopicRef *topics, unsigned count, void *context,
                            MqttMessageHandler onMessage, MqttConnectionHandler onConnection)
{
    static bool registered = false;
    if (registered) return false;
    registered = mqttService().registerReceiver(topics, count, context, onMessage, onConnection);
    return registered;
}

bool mqtt_register_load_receiver(const MqttTopicRef *topics, unsigned count, void *context,
                                 MqttMessageHandler onMessage, MqttConnectionHandler onConnection)
{
    static bool registered = false;
    if (registered) return false;
    registered = mqttService().registerReceiver(topics, count, context, onMessage, onConnection);
    return registered;
}

bool mqtt_publish(MqttTopicId id, const char *payload, const char *instance)
{
    return mqttService().enqueue(id, payload, instance);
}

void mqtt_publish_en(int pwm, double availableWatt)
{
    char value[48];
    snprintf(value, sizeof(value), "%d", pwm);
    mqtt_publish(MqttTopicId::EnergyPwm, value);
    snprintf(value, sizeof(value), "%.2f", availableWatt);
    mqtt_publish(MqttTopicId::EnergyAvailable, value);
}

void mqtt_publish_alarm_temp(int a, int b)
{
    char value[32];
    snprintf(value, sizeof(value), "%d", a);
    mqtt_publish(MqttTopicId::AlarmSensor1, value);
    snprintf(value, sizeof(value), "%d", b);
    mqtt_publish(MqttTopicId::AlarmSensor2, value);
}

void mqtt_publish_modbus_reconnect(const char *ip)
{
    mqtt_publish(MqttTopicId::ModbusReconnect, ip);
}

void mqtt_publish_modbus_wrong_production_val(double value)
{
    char payload[48];
    snprintf(payload, sizeof(payload), "%.2f", value);
    mqtt_publish(MqttTopicId::ModbusWrongProduction, payload);
}

void mqtt_publish_log(char token, const char *message)
{
    const MqttTopicId id = token == 'W' ? MqttTopicId::LogWarning :
                           token == 'E' ? MqttTopicId::LogError :
                           token == 'D' ? MqttTopicId::LogDebug : MqttTopicId::LogInfo;
    mqtt_publish(id, message);
}
#else
void mqtt_publish_log(char, const char *) {}
#endif
