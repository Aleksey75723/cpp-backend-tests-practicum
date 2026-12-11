#include "model.h"

#include <algorithm>
#include <stdexcept>
#include <unordered_set>

namespace model {

namespace {

constexpr double DOG_WIDTH = 0.6;
constexpr double ITEM_WIDTH = 0.0;
constexpr double OFFICE_WIDTH = 0.5;

class GameItemGathererProvider : public collision_detector::ItemGathererProvider {
public:
    GameItemGathererProvider(const std::vector<LostObject>& items,
                             const Map::Offices& offices,
                             const std::vector<collision_detector::Gatherer>& gatherers)
        : items_(items), offices_(offices), gatherers_(gatherers) {
    }

    size_t ItemsCount() const override {
        return items_.size() + offices_.size();
    }

    collision_detector::Item GetItem(size_t idx) const override {
        if (idx < items_.size()) {
            return {items_[idx].pos, ITEM_WIDTH / 2.0};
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

void GameSession::Tick(std::chrono::milliseconds time_delta) {
    std::vector<collision_detector::Gatherer> gatherers;
    gatherers.reserve(dogs_.size());

    const double dt_seconds = std::chrono::duration<double>(time_delta).count();

    for (auto& dog : dogs_) {
        const geom::Point2D start_pos = dog.GetPosition();
        MoveDog(dog, dt_seconds);
        const geom::Point2D end_pos = dog.GetPosition();

        gatherers.push_back(collision_detector::Gatherer{
            .start_pos = start_pos,
            .end_pos = end_pos,
            .width = DOG_WIDTH / 2.0
        });
    }

    HandleCollisions(gatherers);
    GenerateLoot(time_delta);
}

void GameSession::HandleCollisions(const std::vector<collision_detector::Gatherer>& gatherers) {
    const auto& offices = map_.GetOffices();
    GameItemGathererProvider provider(lost_objects_, offices, gatherers);
    const auto events = collision_detector::FindGatherEvents(provider);

    std::unordered_set<size_t> collected_indices;
    const size_t bag_capacity = map_.GetBagCapacity();

    for (const auto& event : events) {
        Dog& dog = dogs_[event.gatherer_id];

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

}  // namespace model
