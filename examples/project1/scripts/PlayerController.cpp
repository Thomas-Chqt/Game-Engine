/*
 * ---------------------------------------------------
 * PlayerController.cpp
 * ---------------------------------------------------
 */

#include <Game-Engine/Components.hpp>
#include <Game-Engine/Entity.hpp>
#include <Game-Engine/Game.hpp>
#include <Game-Engine/Script.hpp>

#include <optional>
#include <utility>

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>

class PlayerController final : public GE::Script
{
    GE_SCRIPT(PlayerController, "PlayerController");

    GE_SCRIPT_PARAM(float, move_speed, 0.05f);
    GE_SCRIPT_PARAM(float, rotate_speed, 0.05f);
    GE_SCRIPT_PARAM(float, jump_height, 0.12f);
    GE_SCRIPT_PARAM(float, gravity, 0.006f);

    void setup(GE::Entity& entity, GE::Game& game) override
    {
        m_entity = entity;
        m_groundHeight = entity.get<GE::TransformComponent>().position.y;
        m_grounded = true;

        auto children = entity.children();
        auto it = std::ranges::find_if(children, [](const GE::Entity& child) -> bool { return child.name() == "camera"; });
        assert(it != children.end());
        m_camera = *it;

        const auto& cameraTransform = m_camera->get<GE::TransformComponent>();
        const glm::vec3 cameraForward = cameraTransform.rotation * glm::vec3(0.0f, 0.0f, -1.0f);
        m_cameraPitch = std::asin(std::clamp(cameraForward.y, -1.0f, 1.0f));

        game.inputContext().setInputCallback<GE::Range2DInput>(
            "player_move",
            [this](const glm::vec2& value) { m_moveInput = value; }
        );

        game.inputContext().setInputCallback<GE::Range2DInput>(
            "player_rotate",
            [this](const glm::vec2& value) { m_rotateInput = value; }
        );

        game.inputContext().setInputCallback<GE::ActionInput>(
            "player_jump",
            [this]
            {
                if (!m_grounded)
                    return;

                m_verticalVelocity = jump_height;
                m_grounded = false;
            }
        );
    }

    void onUpdate(float deltaTime) override
    {
        assert(m_entity.has_value());
        assert(m_camera.has_value());
        // Held inputs dispatch every frame. Released inputs stop dispatching.
        const auto move = std::exchange(m_moveInput, glm::vec2(0.0f));
        const auto rotate = std::exchange(m_rotateInput, glm::vec2(0.0f));
        const bool moving = move != glm::vec2(0.0f);
        const bool rotating = rotate != glm::vec2(0.0f);
        if (!moving && !rotating && m_grounded)
            return;

        // Saved parameters are tuned in units per 60 FPS frame.
        const float frames = deltaTime * 60.0f;
        auto& transform = m_entity->get<GE::TransformComponent>();
        if (moving)
        {
            const auto forward = transform.rotation * glm::vec3(0.0f, 0.0f, -1.0f);
            const auto right = transform.rotation * glm::vec3(1.0f, 0.0f, 0.0f);
            transform.position += (right * move.x + forward * move.y) * (move_speed * frames);
        }
        if (rotating)
        {
            const float angle = rotate_speed * frames;
            const auto yawDelta = glm::angleAxis(rotate.y * angle, glm::vec3(0.0f, 1.0f, 0.0f));
            transform.rotation = glm::normalize(yawDelta * transform.rotation);
            m_cameraPitch = std::clamp(m_cameraPitch + rotate.x * angle, glm::radians(-89.0f), glm::radians(89.0f));
            m_camera->get<GE::TransformComponent>().rotation = glm::angleAxis(m_cameraPitch, glm::vec3(1.0f, 0.0f, 0.0f));
        }

        if (!m_grounded)
        {
            // Integrate gravity over the full interval while preserving the original 60 FPS step.
            transform.position.y += (m_verticalVelocity - 0.5f * gravity * (frames - 1.0f)) * frames;
            m_verticalVelocity -= gravity * frames;
            if (transform.position.y <= m_groundHeight)
            {
                transform.position.y = m_groundHeight;
                m_verticalVelocity = 0.0f;
                m_grounded = true;
            }
        }
        m_entity->updateTransformHierarchy();
    }

private:
    std::optional<GE::Entity> m_entity;
    std::optional<GE::Entity> m_camera;
    glm::vec2 m_moveInput{0.0f};
    glm::vec2 m_rotateInput{0.0f};
    float m_groundHeight = 0.0f;
    float m_verticalVelocity = 0.0f;
    float m_cameraPitch = 0.0f;
    bool m_grounded = true;
};
