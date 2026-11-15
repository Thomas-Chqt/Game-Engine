#pragma once

#include <Game-Engine/Components.hpp>
#include <Game-Engine/Entity.hpp>
#include <Game-Engine/Game.hpp>
#include <Game-Engine/Script.hpp>

class TestScript final : public GE::Script
{
    GE_SCRIPT(TestScript, "TestScript");
    GE_SCRIPT_PARAM(float, speed, 2.5f);
    GE_SCRIPT_PARAM(bool, enabled, true);
    GE_SCRIPT_PARAM(std::string, label, std::string("default"));

public:
    void setup(GE::Entity& entity, GE::Game&) override
    {
        wasSetup = entity.has<GE::TransformComponent>();
        setupCount++;
    }

    void onUpdate() override { updateCount++; }
    void teardown(GE::Entity&, GE::Game&) override { teardownCount++; }

    bool wasSetup = false;
    int64_t setupCount = 0;
    int64_t updateCount = 0;
    int64_t teardownCount = 0;
};
