#include <Zeyrixon/Core/Core.h>
#include <Zeyrixon/Core/Log.h>

#include <Zeyrixon/World/Components.h>
#include <Zeyrixon/World/Entity.h>

#include <angelscript.h>
#include <scriptstdstring/scriptstdstring.h>
#include <scriptarray/scriptarray.h>
#include <scriptmath/scriptmath.h>
#include <scriptbuilder/scriptbuilder.h>
#include <autowrapper/aswrappedcall.h>

#include <glm/glm.hpp>

#include <entt.hpp>

namespace Zeyrixon
{
    class World;

    namespace
    {
        // ------------------------------------------------------------------------------------
        //  Vec3: the vector type scripts see. It is its own small struct (not glm::vec3) so the
        //  script API stays stable even if the math library changes.
        // ------------------------------------------------------------------------------------
        struct ScriptVec3
        {
            float x = 0.f, y = 0.f, z = 0.f;

            ScriptVec3() = default;
            ScriptVec3(float x, float y, float z) : x(x), y(y), z(z) {}
            ScriptVec3(const glm::vec3& v) : x(v.x), y(v.y), z(v.z) {}
            operator glm::vec3() const { return { x, y, z }; }

            ScriptVec3 Add(const ScriptVec3& o) const { return { x + o.x, y + o.y, z + o.z }; }
            ScriptVec3 Sub(const ScriptVec3& o) const { return { x - o.x, y - o.y, z - o.z }; }
            ScriptVec3 Mul(float s) const { return { x * s, y * s, z * s }; }
            ScriptVec3 Div(float s) const { return { x / s, y / s, z / s }; }
            ScriptVec3 Neg() const { return { -x, -y, -z }; }

            ScriptVec3& AddAssign(const ScriptVec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
            ScriptVec3& SubAssign(const ScriptVec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
            ScriptVec3& MulAssign(float s) { x *= s; y *= s; z *= s; return *this; }

            bool Equals(const ScriptVec3& o) const { return x == o.x && y == o.y && z == o.z; }

            float Dot(const ScriptVec3& o) const { return x * o.x + y * o.y + z * o.z; }
            ScriptVec3 Cross(const ScriptVec3& o) const
            {
                return { y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x };
            }
            float LengthSquared() const { return Dot(*this); }
            float Length() const { return std::sqrt(LengthSquared()); }
            float Distance(const ScriptVec3& o) const { return Sub(o).Length(); }
            ScriptVec3 Normalized() const
            {
                const float length = Length();
                return length > 0.f ? Div(length) : ScriptVec3{};
            }
        };

        // ------------------------------------------------------------------------------------
        //  Vec2, the vector type scripts see. It is its own small struct (not glm::vec2) so the
        //  script API stays stable even if the math library changes.
        // ------------------------------------------------------------------------------------
        struct ScriptVec2
        {
            float x = 0.f, y = 0.f;

            ScriptVec2() = default;
            ScriptVec2(float x, float y) : x(x), y(y) {}
            ScriptVec2(const glm::vec2& v) : x(v.x), y(v.y) {}
            operator glm::vec2() const { return { x, y }; }

            ScriptVec2 Add(const ScriptVec2& o) const { return { x + o.x, y + o.y }; }
            ScriptVec2 Sub(const ScriptVec2& o) const { return { x - o.x, y - o.y }; }
            ScriptVec2 Mul(float s) const { return { x * s, y * s }; }
            ScriptVec2 Div(float s) const { return { x / s, y / s }; }
            ScriptVec2 Neg() const { return { -x, -y }; }

            ScriptVec2& AddAssign(const ScriptVec2& o) { x += o.x; y += o.y; return *this; }
            ScriptVec2& SubAssign(const ScriptVec2& o) { x -= o.x; y -= o.y; return *this; }
            ScriptVec2& MulAssign(float s) { x *= s; y *= s; return *this; }

            bool Equals(const ScriptVec2& o) const { return x == o.x && y == o.y; }

            float Dot(const ScriptVec2& o) const { return x * o.x + y * o.y; }
            float Cross(const ScriptVec2& o) const   // 2D cross product is a scalar
            {
                return x * o.y - y * o.x;
            }
            float LengthSquared() const { return Dot(*this); }
            float Length() const { return std::sqrt(LengthSquared()); }
            float Distance(const ScriptVec2& o) const { return Sub(o).Length(); }
            ScriptVec2 Normalized() const
            {
                const float length = Length();
                return length > 0.f ? Div(length) : ScriptVec2{};
            }
        };

        // ------------------------------------------------------------------------------------
        //  Entity: what a script holds to refer to an entity. It is a handle, not the entity
        //  itself: it remembers which entity and which world, and checks that the entity still
        //  exists every time it is used.
        // ------------------------------------------------------------------------------------
        World* s_CurrentWorld = nullptr;

        struct ScriptEntity
        {
            entt::entity Handle = entt::null;
            World* WorldPtr = nullptr;

            bool IsValid() const
            {
                return WorldPtr && WorldPtr == s_CurrentWorld && WorldPtr->GetRegistry().valid(Handle);
            }

            // Returns null (and logs) when the entity is gone or was never set.
            template<typename T>
            T* Get(const char* what) const
            {
                if (!IsValid())
                {
                    Z_ERROR("Script used '{0}' on an invalid Entity (is the 'Entity entity;' member "
                            "declared, and was the entity deleted?)", what);
                    return nullptr;
                }
                return WorldPtr->GetRegistry().try_get<T>(Handle);
            }

            std::string GetName() const
            {
                auto* tag = Get<TagComponent>("name");
                return tag ? tag->Tag : std::string();
            }
            void SetName(const std::string& name)
            {
                if (auto* tag = Get<TagComponent>("name"))
                    tag->Tag = name;
            }

            ScriptVec3 GetPosition() const
            {
                auto* t = Get<TransformComponent>("position");
                return t ? ScriptVec3(t->Position) : ScriptVec3();
            }
            void SetPosition(const ScriptVec3& v)
            {
                if (auto* t = Get<TransformComponent>("position"))
                    t->Position = v;
            }

            // Scripts work in degrees (like the editor's Properties panel); the component stores radians.
            /* Moves the entity by `delta`, stopping at (and sliding along) static colliders instead of passing
               through them. For entities with a Collider and a Kinematic RigidBody. Returns true if something
               got in the way. Unlike `position = ...`, which teleports. */
            bool Move(const ScriptVec3& delta)
            {
                if (!IsValid())
                {
                    Z_ERROR("Script used 'Move' on an invalid Entity (is the 'Entity entity;' member "
                            "declared, and was the entity deleted?)");
                    return false;
                }
                return WorldPtr->MoveAndSlide(Handle, glm::vec3(delta));
            }

            ScriptVec3 GetRotation() const
            {
                auto* t = Get<TransformComponent>("rotation");
                return t ? ScriptVec3(glm::degrees(t->Rotation)) : ScriptVec3();
            }
            void SetRotation(const ScriptVec3& degrees)
            {
                if (auto* t = Get<TransformComponent>("rotation"))
                    t->Rotation = glm::radians(glm::vec3(degrees));
            }

            ScriptVec3 GetScale() const
            {
                auto* t = Get<TransformComponent>("scale");
                return t ? ScriptVec3(t->Scale) : ScriptVec3(1.f, 1.f, 1.f);
            }
            void SetScale(const ScriptVec3& v)
            {
                if (auto* t = Get<TransformComponent>("scale"))
                    t->Scale = v;
            }

            // Which way the entity faces. Same order as TransformComponent::GetMatrix, and like
            // the camera, "forward" is the local -Z axis.
            glm::mat3 RotationMatrix() const
            {
                auto* t = Get<TransformComponent>("Forward/Right/Up");
                if (!t)
                    return glm::mat3(1.f);

                const glm::mat4 identity(1.f);
                return glm::mat3(
                    glm::rotate(identity, t->Rotation.z, glm::vec3(0.f, 0.f, 1.f))
                  * glm::rotate(identity, t->Rotation.y, glm::vec3(0.f, 1.f, 0.f))
                  * glm::rotate(identity, t->Rotation.x, glm::vec3(1.f, 0.f, 0.f)));
            }
            ScriptVec3 Forward() const { return ScriptVec3(RotationMatrix() * glm::vec3(0.f, 0.f, -1.f)); }
            ScriptVec3 Right()   const { return ScriptVec3(RotationMatrix() * glm::vec3(1.f, 0.f, 0.f)); }
            ScriptVec3 Up()      const { return ScriptVec3(RotationMatrix() * glm::vec3(0.f, 1.f, 0.f)); }

            asQWORD GetID() const
            {
                auto* id = Get<IDComponent>("id");
                return id ? id->ID : 0;
            }

            ScriptEntity GetParent() const
            {
                if (!IsValid()) return {};
                const Zeyrixon::Entity parent = WorldPtr->GetParent(Zeyrixon::Entity{ Handle, WorldPtr });
                return parent ? ScriptEntity{ parent.Handle(), WorldPtr } : ScriptEntity{};
            }

            CScriptArray* GetChildren() const;
        };

        struct ScriptRaycastHit
        {
            bool Hit = false;
            ScriptEntity Entity;
            ScriptVec3 Point;
            ScriptVec3 Normal;
            float Distance = 0.0f;
        };
    }
}