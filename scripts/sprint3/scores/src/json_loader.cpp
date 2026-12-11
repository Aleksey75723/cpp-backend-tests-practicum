#include "json_loader.h"

#include <boost/json.hpp>
#include <fstream>
#include <sstream>

namespace json_loader {

namespace json = boost::json;
using namespace std::literals;

model::Game LoadGame(const std::filesystem::path& json_path) {
    std::ifstream file(json_path);
    if (!file.is_open()) {
        throw std::runtime_error("Failed to open config file");
    }
    std::stringstream buffer;
    buffer << file.rdbuf();

    const auto root = json::parse(buffer.str()).as_object();
    model::Game game;

    double default_dog_speed = 1.0;
    if (const auto* it = root.if_contains("defaultDogSpeed")) {
        default_dog_speed = it->as_double();
    }
    game.SetDefaultDogSpeed(default_dog_speed);

    size_t default_bag_capacity = 3;
    if (const auto* it = root.if_contains("defaultBagCapacity")) {
        default_bag_capacity = static_cast<size_t>(it->as_int64());
    }
    game.SetDefaultBagCapacity(default_bag_capacity);

    if (const auto* loot_cfg = root.if_contains("lootGeneratorConfig")) {
        const auto& cfg_obj = loot_cfg->as_object();
        game.SetLootGeneratorConfig(
            cfg_obj.at("period").as_double(),
            cfg_obj.at("probability").as_double()
        );
    }

    for (const auto& map_val : root.at("maps").as_array()) {
        const auto& map_obj = map_val.as_object();
        model::Map map(
            model::Map::Id{std::string(map_obj.at("id").as_string())},
            std::string(map_obj.at("name").as_string())
        );

        double map_speed = default_dog_speed;
        if (const auto* it = map_obj.if_contains("dogSpeed")) {
            map_speed = it->as_double();
        }
        map.SetDogSpeed(map_speed);

        size_t map_bag_capacity = default_bag_capacity;
        if (const auto* it = map_obj.if_contains("bagCapacity")) {
            map_bag_capacity = static_cast<size_t>(it->as_int64());
        }
        map.SetBagCapacity(map_bag_capacity);

        std::vector<int> loot_values;
        if (const auto* loot_types = map_obj.if_contains("lootTypes")) {
            for (const auto& lt_val : loot_types->as_array()) {
                const auto& lt_obj = lt_val.as_object();
                int value = 0;
                if (const auto* val_it = lt_obj.if_contains("value")) {
                    value = static_cast<int>(val_it->as_int64());
                }
                loot_values.push_back(value);
            }
        }
        map.SetLootValues(std::move(loot_values));

        game.AddMap(std::move(map));
    }

    return game;
}

}  // namespace json_loader
