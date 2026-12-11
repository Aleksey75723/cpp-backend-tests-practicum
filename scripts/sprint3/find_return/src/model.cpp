#include "model.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_set>

namespace model {
using namespace std::literals;

namespace {
constexpr double HALF_ROAD_WIDTH = 0.4;
constexpr double DOG_WIDTH = 0.6;
constexpr double ITEM_WIDTH = 0.0;
constexpr double OFFICE_WIDTH = 0.5;
constexpr double EPS = 1e-9;

bool ContainsPoint(const Map::RoadBounds& b, Position pos) noexcept {
    return pos.x >= b.min_x - EPS && pos.x <= b.max_x + EPS &&
           pos.y >= b.min_y - EPS && pos.y <= b.max_y + EPS;
}

class GameItemGathererProvider : public collision_detector::ItemGathererProvider {
public:
    GameItemGathererProvider(const std::vector<LostObject>& items,
                             const Map::Offices& offices,
                             const std::vector<collision_detector::Gatherer>& gatherers)
        : items_(items)
        , offices_(offices)
        , gatherers_(gatherers) {
    }

    size_t ItemsCount() const override {
        return items_.size() + offices_.size();
    }

    collision_detector::Item GetItem(size_t idx) const override {
        if (idx < items_.size()) {
            return {{items_[idx].pos.x, items_[idx].pos.y}, ITEM_WIDTH / 2.0};
        }
        const auto& office = offices_[idx - items_.size()];
        return {{static_cast<double>(office.GetPosition().x),
                 static_cast<double>(office.GetPosition().y)},
                OFFICE_WIDTH / 2.0};
    }

    size_t GatherersCount() const override {
        return gatherers_.size();
    }

    collision_detector::Gatherer GetGatherer(size_t idx) const override {
        return gatherers_[idx];
    }

private:
    const std::vector<LostObject>& items_;
    const Map::Offices& offices_;
    const std::vector<collision_detector::Gatherer>& gatherers_;
};

}  // namespace

void Map::AddRoad(const Road& road) {
    roads_.emplace_back(road);
    if (road.IsHorizontal()) {
        auto [min_x, max_x] = std::minmax(road.GetStart().x, road.GetEnd().x);
        Coord y = road.GetStart().y;
        RoadBounds bounds{
            static_cast<double>(min_x) - HALF_ROAD_WIDTH,
            static_cast<double>(max_x) + HALF_ROAD_WIDTH,
            static_cast<double>(y) - HALF_ROAD_WIDTH,
            static_cast<double>(y) + HALF_ROAD_WIDTH
        };
        horizontal_roads_[y].push_back(bounds);
    } else {
        auto [min_y, max_y] = std::minmax(road.GetStart().y, road.GetEnd().y);
        Coord x = road.GetStart().x;
        RoadBounds bounds{
            static_cast<double>(x) - HALF_ROAD_WIDTH,
            static_cast<double>(x) + HALF_ROAD_WIDTH,
            static_cast<double>(min_y) - HALF_ROAD_WIDTH,
            static_cast<double>(max_y) + HALF_ROAD_WIDTH
        };
        vertical_roads_[x].push_back(bounds);
    }
}

std::vector<Map::RoadBounds> Map::FindRoadsContaining(Position pos) const {
    std::vector<RoadBounds> result;

    auto collect_roads = [&result, pos](const auto& roads_map, double coord) {
        Coord base = static_cast<Coord>(std::round(coord));
        for (Coord c = base - 1; c <= base + 1; ++c) {
            if (auto it = roads_map.find(c); it != roads_map.end()) {
                for (const auto& b : it->second) {
                    if (ContainsPoint(b, pos)) {
                        result.push_back(b);
                    }
                }
            }
        }
    };

    collect_roads(horizontal_roads_, pos.y);
    collect_roads(vertical_roads_, pos.x);

    return result;
}

void Map::AddOffice(Office office) {
    if (warehouse_id_to_index_.contains(office.GetId())) {
        throw std::invalid_argument("Duplicate warehouse");
    }

    const size_t index = offices_.size();
    Office& o = offices_.emplace_back(std::move(office));
    try {
        warehouse_id_to_index_.emplace(o.GetId(), index);
    } catch (...) {
        offices_.pop_back();
        throw;
    }
}

Position GameSession::GenerateRandomRoadPosition() {
    const auto& roads = map_.GetRoads();
    if (roads.empty()) {
        return {0.0, 0.0};
    }

    std::uniform_int_distribution<std::size_t> road_dist(0, roads.size() - 1);
    const auto& road = roads[road_dist(gen_)];
    const auto start = road.GetStart();
    const auto end = road.GetEnd();

    if (road.IsHorizontal()) {
        auto [min_x, max_x] = std::minmax(static_cast<double>(start.x), static_cast<double>(end.x));
        std::uniform_real_distribution<double> x_dist(min_x, max_x);
        return {x_dist(gen_), static_cast<double>(start.y)};
    } else {
        auto [min_y, max_y] = std::minmax(static_cast<double>(start.y), static_cast<double>(end.y));
        std::uniform_real_distribution<double> y_dist(min_y, max_y);
        return {static_cast<double>(start.x), y_dist(gen_)};
    }
}

Position GameSession::GenerateStartPosition() {
    if (randomize_spawn_points_) {
        return GenerateRandomRoadPosition();
    }
    const auto& roads = map_.GetRoads();
    if (roads.empty()) {
        return {0.0, 0.0};
    }
    const auto start = roads.front().GetStart();
    return {static_cast<double>(start.x), static_cast<double>(start.y)};
}


std::shared_ptr<Dog> GameSession::AddDog(std::string name) {
    auto dog = std::make_shared<Dog>(Dog::Id{next_dog_id_++}, std::move(name), GenerateStartPosition());
    dogs_.push_back(dog);
    return dog;
}

void GameSession::SpawnLoot(std::chrono::milliseconds delta) {
    if (map_.GetRoads().empty()) {
        return;
    }

    const unsigned generated_count = loot_generator_.Generate(
        delta,
        static_cast<unsigned>(lost_objects_.size()),
        static_cast<unsigned>(dogs_.size())
    );

    if (generated_count == 0) {
        return;
    }

    const std::size_t loot_types_count = map_.GetLootTypesCount();
    std::uniform_int_distribution<std::size_t> type_dist(
        0, loot_types_count > 0 ? loot_types_count - 1 : 0
    );

    for (unsigned i = 0; i < generated_count; ++i) {
        LostObject obj{
            LostObject::Id{next_lost_object_id_++},
            type_dist(gen_),
            GenerateRandomRoadPosition()
        };
        lost_objects_.push_back(std::move(obj));
    }
}


void GameSession::Tick(std::chrono::milliseconds delta) {
    double dt = static_cast<double>(delta.count()) / 1000.0;
    if (dt > 0.0) {
        std::vector<collision_detector::Gatherer> gatherers;
        gatherers.reserve(dogs_.size());

        for (auto& dog : dogs_) {
            const Position start_pos = dog->GetPosition();
            MoveDog(*dog, dt);
            const Position end_pos = dog->GetPosition();

            gatherers.push_back(collision_detector::Gatherer{
                .start_pos = {start_pos.x, start_pos.y},
                .end_pos = {end_pos.x, end_pos.y},
                .width = DOG_WIDTH / 2.0
            });
        }

        HandleCollisions(gatherers);
    }

    SpawnLoot(delta);
}

void GameSession::HandleCollisions(const std::vector<collision_detector::Gatherer>& gatherers) {
    const auto& offices = map_.GetOffices();
    GameItemGathererProvider provider(lost_objects_, offices, gatherers);
    const auto events = collision_detector::FindGatherEvents(provider);

    std::unordered_set<size_t> collected_indices;
    const std::size_t bag_capacity = map_.GetBagCapacity();

    for (const auto& event : events) {
        Dog& dog = *dogs_[event.gatherer_id];

        if (event.item_id < lost_objects_.size()) {
            if (collected_indices.contains(event.item_id) || dog.IsBagFull(bag_capacity)) {
                continue;
            }
            dog.AddToBag(lost_objects_[event.item_id]);
            collected_indices.insert(event.item_id);
        } else {
            int earned_points = 0;
            for (const auto& item : dog.GetBag()) {
                earned_points += map_.GetLootValue(item.type);
            }
            dog.AddScore(earned_points);
            dog.ClearBag();
        }
    }

    if (!collected_indices.empty()) {
        LostObjects remaining_objects;
        remaining_objects.reserve(lost_objects_.size() - collected_indices.size());
        for (size_t i = 0; i < lost_objects_.size(); ++i) {
            if (!collected_indices.contains(i)) {
                remaining_objects.push_back(std::move(lost_objects_[i]));
            }
        }
        lost_objects_ = std::move(remaining_objects);
    }
}

void GameSession::MoveDog(Dog& dog, double dt) {
    Speed speed = dog.GetSpeed();
    if (speed.vx == 0.0 && speed.vy == 0.0) {
        return;
    }

    Position cur = dog.GetPosition();
    Position target{cur.x + speed.vx * dt, cur.y + speed.vy * dt};

    while (true) {
        auto roads = map_.FindRoadsContaining(cur);
        if (roads.empty()) {
            dog.SetPosition(cur);
            dog.SetSpeed({0.0, 0.0});
            return;
        }

        if (speed.vx > 0.0) {
            double max_x = cur.x;
            for (const auto& r : roads) {
                max_x = std::max(max_x, r.max_x);
            }
            if (max_x >= target.x - EPS) {
                dog.SetPosition(target);
                return;
            }
            if (max_x <= cur.x + EPS) {
                dog.SetPosition({max_x, cur.y});
                dog.SetSpeed({0.0, 0.0});
                return;
            }
            cur.x = max_x;
        } else if (speed.vx < 0.0) {
            double min_x = cur.x;
            for (const auto& r : roads) {
                min_x = std::min(min_x, r.min_x);
            }
            if (min_x <= target.x + EPS) {
                dog.SetPosition(target);
                return;
            }
            if (min_x >= cur.x - EPS) {
                dog.SetPosition({min_x, cur.y});
                dog.SetSpeed({0.0, 0.0});
                return;
            }
            cur.x = min_x;
        } else if (speed.vy > 0.0) {
            double max_y = cur.y;
            for (const auto& r : roads) {
                max_y = std::max(max_y, r.max_y);
            }
            if (max_y >= target.y - EPS) {
                dog.SetPosition(target);
                return;
            }
            if (max_y <= cur.y + EPS) {
                dog.SetPosition({cur.x, max_y});
                dog.SetSpeed({0.0, 0.0});
                return;
            }
            cur.y = max_y;
        } else if (speed.vy < 0.0) {
            double min_y = cur.y;
            for (const auto& r : roads) {
                min_y = std::min(min_y, r.min_y);
            }
            if (min_y <= target.y + EPS) {
                dog.SetPosition(target);
                return;
            }
            if (min_y >= cur.y - EPS) {
                dog.SetPosition({cur.x, min_y});
                dog.SetSpeed({0.0, 0.0});
                return;
            }
            cur.y = min_y;
        }
    }
}

void Game::AddMap(Map map) {
    const size_t index = maps_.size();
    if (auto [it, inserted] = map_id_to_index_.emplace(map.GetId(), index); !inserted) {
        throw std::invalid_argument("Map with id "s + *map.GetId() + " already exists"s);
    } else {
        try {
            maps_.emplace_back(std::move(map));
        } catch (...) {
            map_id_to_index_.erase(it);
            throw;
        }
    }
}

std::shared_ptr<GameSession> Game::FindOrCreateSession(const Map::Id& map_id) {
    const Map* map = FindMap(map_id);
    if (!map) {
        return nullptr;
    }

    if (auto it = sessions_.find(map_id); it != sessions_.end()) {
        return it->second;
    }

    auto session = std::make_shared<GameSession>(*map, randomize_spawn_points_, loot_config_);
    sessions_.emplace(map_id, session);
    return session;
}

void Game::Tick(std::chrono::milliseconds delta) {
    for (auto& [id, session] : sessions_) {
        session->Tick(delta);
    }
}

}  // namespace model
