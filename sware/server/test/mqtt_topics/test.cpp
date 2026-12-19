#include "devices/mqttTopics.h"

#include <cassert>
#include <cstring>
#include <iostream>

int main()
{
    char first[64];
    char second[64];
    for (unsigned i = 0; i < static_cast<unsigned>(MqttTopicId::Count); ++i) {
        const auto id = static_cast<MqttTopicId>(i);
        const auto *spec = mqttTopicSpec(id);
        assert(spec && spec->id == id && spec->path);
        const char *instance = (id == MqttTopicId::LoadState || id == MqttTopicId::LoadSet)
            ? "load2" : nullptr;
        assert(mqttTopicFormat({id, instance}, first, sizeof(first)));
        for (unsigned j = 0; j < i; ++j) {
            const auto prior = static_cast<MqttTopicId>(j);
            const char *priorInstance = (prior == MqttTopicId::LoadState ||
                prior == MqttTopicId::LoadSet) ? "load2" : nullptr;
            assert(mqttTopicFormat({prior, priorInstance}, second, sizeof(second)));
            assert(std::strcmp(first, second) != 0); // No two definitions collide.
        }
    }
    assert(!mqttTopicSpec(MqttTopicId::None));
    assert(!mqttTopicFormat({MqttTopicId::LoadSet}, first, sizeof(first)));
    assert(!mqttTopicFormat({MqttTopicId::LoadSet, "a/b"}, first, sizeof(first)));
    assert(!mqttTopicFormat({MqttTopicId::LoadSet, "load2"}, first, 8));
    assert(mqttTopicFormat({MqttTopicId::HeatPumpOn, "wp"}, first, sizeof(first)));
    assert(std::strcmp(first, "wp/on") == 0); // Fixed path with load routing metadata.
    assert(mqttTopicFormat({MqttTopicId::LoadSet, "load2"}, first, sizeof(first)));
    assert(std::strcmp(first, "energy/loads/load2/set") == 0);

    const auto *evu = mqttTopicSpec(MqttTopicId::EvuOn);
    assert(evu->direction == MqttDirection::Publish &&
           evu->delivery == MqttDelivery::EvuSnapshot && !evu->retained);
    const auto *boiler = mqttTopicSpec(MqttTopicId::BoilerPower);
    assert(boiler->delivery == MqttDelivery::HeatingSnapshot && boiler->retained);
    const auto *load = mqttTopicSpec(MqttTopicId::LoadSet);
    assert(load->delivery == MqttDelivery::LoadCommand && load->maxQueueAgeMs == 10000);
    const auto *weather = mqttTopicSpec(MqttTopicId::WeatherForecast);
    assert(std::strcmp(weather->path, "energy/weather/forecast") == 0);
    assert(weather->direction == MqttDirection::Publish && !weather->retained);
    std::cout << "MQTT topic catalog tests passed\n";
}
