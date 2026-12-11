#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cmath>

#include "../src/model.h"

using namespace std::literals;

namespace {

bool IsPointOnRoad(const model::Road& road, model::Position pos) {
    constexpr double EPS = 1e-6;
    if (road.IsHorizontal()) {
        auto [min_x, max_x] = std::minmax(road.GetStart().x, road.GetEnd().x);
        double y = static_cast<double>(road.GetStart().y);
        return pos.x >= min_x - EPS && pos.x <= max_x + EPS && std::abs(pos.y - y) <= EPS;
    } else {
        auto [min_y, max_y] = std::minmax(road.GetStart().y, road.GetEnd().y);
        double x = static_cast<double>(road.GetStart().x);
        return pos.y >= min_y - EPS && pos.y <= max_y + EPS && std::abs(pos.x - x) <= EPS;
    }
}

bool IsPointOnAnyRoad(const model::Map& map, model::Position pos) {
    for (const auto& road : map.GetRoads()) {
        if (IsPointOnRoad(road, pos)) {
            return true;
        }
    }
    return false;
}

}  // namespace

SCENARIO("Loot generation in GameSession") {
    GIVEN("A game with a map containing roads and loot types") {
        model::Game game;
        game.SetLootGeneratorConfig(model::LootGeneratorConfig{
            .period = 1000ms,
            .probability = 1.0
        });

        model::Map map{model::Map::Id{"map1"s}, "Test Map"s};
        map.AddRoad(model::Road{model::Road::HORIZONTAL, {0, 0}, 10});
        map.AddRoad(model::Road{model::Road::VERTICAL, {10, 0}, 20});
        map.SetLootTypesCount(3);
        game.AddMap(std::move(map));

        auto session = game.FindOrCreateSession(model::Map::Id{"map1"s});
        REQUIRE(session != nullptr);

        WHEN("No dogs are in the session") {
            game.Tick(5000ms);

            THEN("No lost objects are spawned") {
                CHECK(session->GetLostObjects().empty());
            }
        }

        WHEN("Dogs join the session and time passes") {
            session->AddDog("Alice"s);
            session->AddDog("Bob"s);

            for (int i = 0; i < 10; ++i) {
                game.Tick(1000ms);
            }

            THEN("Lost objects are spawned up to the number of dogs") {
                const auto& objects = session->GetLostObjects();
                REQUIRE(!objects.empty());
                REQUIRE(objects.size() <= 2);

                for (const auto& obj : objects) {
                    CAPTURE(obj.id, obj.type, obj.pos.x, obj.pos.y);
                    CHECK(obj.type < 3);
                    CHECK(IsPointOnAnyRoad(session->GetMap(), obj.pos));
                }
            }

            AND_WHEN("More time passes without adding new dogs") {
                for (int i = 0; i < 20; ++i) {
                    game.Tick(1000ms);
                }

                THEN("Total lost objects never exceed the number of dogs") {
                    const auto& objects = session->GetLostObjects();
                    CHECK(objects.size() == 2);
                }
            }
        }
    }
}
