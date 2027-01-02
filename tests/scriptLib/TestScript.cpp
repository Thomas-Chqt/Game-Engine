#include <Game-Engine/Components.hpp>
#include <Game-Engine/Entity.hpp>
#include <Game-Engine/Game.hpp>
#include <Game-Engine/Script.hpp>

#include <optional>

class TestScript final : public GE::Script
{
    GE_SCRIPT(TestScript, "TestScript");
    GE_SCRIPT_PARAM(float, speed, 2.5f);
    GE_SCRIPT_PARAM(bool, enabled, true);
    GE_SCRIPT_PARAM(std::string, label, std::string("default"));

    void setup(GE::Entity& entity, GE::Game& game) override
    {
        (void)game;
        if (entity.has<GE::TransformComponent>())
            m_entity = entity;
    }

    void onUpdate(float deltaTime) override
    {
        if (m_entity)
            m_entity->get<GE::TransformComponent>().position.x += deltaTime;
    }

    std::optional<GE::Entity> m_entity;
};
