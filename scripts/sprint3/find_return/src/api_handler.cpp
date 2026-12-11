#include "api_handler.h"

#include <boost/json.hpp>
#include <string>
#include <utility>

namespace http_handler {

namespace json = boost::json;
using namespace std::literals;

namespace {

std::string DirectionToString(model::Direction dir) {
    switch (dir) {
        case model::Direction::NORTH:
            return "U";
        case model::Direction::SOUTH:
            return "D";
        case model::Direction::WEST:
            return "L";
        case model::Direction::EAST:
            return "R";
    }
    return "U";
}

}  // namespace

json::object MakeGameStateJson(const model::GameSession& session) {
    json::object players_obj;
    for (const auto& dog : session.GetDogs()) {
        json::array bag_arr;
        for (const auto& item : dog.GetBag()) {
            bag_arr.push_back(json::object{
                {"id", item.id},
                {"type", item.type}
            });
        }

        players_obj[std::to_string(*dog.GetId())] = json::object{
            {"pos", json::array{dog.GetPosition().x, dog.GetPosition().y}},
            {"speed", json::array{dog.GetSpeed().vx, dog.GetSpeed().vy}},
            {"dir", DirectionToString(dog.GetDirection())},
            {"bag", std::move(bag_arr)},
            {"score", dog.GetScore()}
        };
    }

    json::object lost_objects_obj;
    for (const auto& obj : session.GetLostObjects()) {
        lost_objects_obj[std::to_string(obj.id)] = json::object{
            {"type", obj.type},
            {"pos", json::array{obj.pos.x, obj.pos.y}}
        };
    }

    return json::object{
        {"players", std::move(players_obj)},
        {"lostObjects", std::move(lost_objects_obj)}
    };
}

}  // namespace http_handler
