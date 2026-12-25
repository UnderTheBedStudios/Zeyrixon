#include <pch.h>

#include <Zeyrixon/World/ComponentRegistry.h>
#include <Zeyrixon/World/Components.h>

#include <cstdio>

namespace{
    std::string Vec3ToString(const glm::vec3& v)
    {
        char buffer[96];
        std::snprintf(buffer, sizeof(buffer), "%.9g %.9g %.9g", v.x, v.y, v.z);
        return buffer;
    }

    glm::vec3 StringToVec3(const char* text, const glm::vec3& fallback)
    {
        glm::vec3 v;
        if (std::sscanf(text, "%f %f %f", &v.x, &v.y, &v.z) != 3)
            return fallback;
        return v;
    }

    std::string Vec4ToString(const glm::vec4& v)
    {
        char buffer[128];
        std::snprintf(buffer, sizeof(buffer), "%.9g %.9g %.9g %.9g", v.x, v.y, v.z, v.w);
        return buffer;
    }

    glm::vec4 StringToVec4(const char* text, const glm::vec4& fallback)
    {
        glm::vec4 v;
        if (std::sscanf(text, "%f %f %f %f", &v.x, &v.y, &v.z, &v.w) != 4)
            return fallback;
        return v;
    }
}

namespace Zeyrixon
{
    namespace
    {
        void WriteMaterialSlot(const MaterialSlot& s, pugi::xml_node n)
        {
            n.append_attribute("Name") = s.Name.c_str();
            n.append_attribute("Index") = s.SubmeshIndex;
            n.append_attribute("Albedo") = Vec3ToString(s.Albedo).c_str();
            n.append_attribute("Metallic") = s.Metallic;
            n.append_attribute("Roughness") = s.Roughness;
            n.append_attribute("AO") = s.AO;
            n.append_attribute("AlbedoMap") = s.AlbedoMap.c_str();
            n.append_attribute("NormalMap") = s.NormalMap.c_str();
            n.append_attribute("RoughnessMap") = s.RoughnessMap.c_str();
            n.append_attribute("MetallicMap") = s.MetallicMap.c_str();
            n.append_attribute("AOMap") = s.AOMap.c_str();
            n.append_attribute("Packed") = s.PackedMetallicRoughness;
        }

        void WriteColliderSlot(const ColliderSlot& s, pugi::xml_node n)
        {
            n.append_attribute("Name") = s.Name.c_str();
            n.append_attribute("Index") = s.SubmeshIndex;
            n.append_attribute("Shape") = static_cast<int>(s.Shape);
            n.append_attribute("Offset") = Vec3ToString(s.Offset).c_str();
            n.append_attribute("HalfExtents") = Vec3ToString(s.HalfExtents).c_str();
            n.append_attribute("Radius") = s.Radius;
            n.append_attribute("Height") = s.Height;
        }

        ColliderSlot ReadColliderSlot(pugi::xml_node n)
        {
            ColliderSlot s;
            s.Name = n.attribute("Name").as_string();
            s.SubmeshIndex = n.attribute("Index").as_int(-1);
            const int shape = n.attribute("Shape").as_int(static_cast<int>(s.Shape));
            s.Shape = (shape >= 0 && shape <= 2) ? static_cast<ColliderShape>(shape) : ColliderShape::Box;
            s.Offset = StringToVec3(n.attribute("Offset").as_string(""), s.Offset);
            s.HalfExtents = StringToVec3(n.attribute("HalfExtents").as_string(""), s.HalfExtents);
            s.Radius = n.attribute("Radius").as_float(s.Radius);
            s.Height = n.attribute("Height").as_float(s.Height);
            return s;
        }

        MaterialSlot ReadMaterialSlot(pugi::xml_node n)
        {
            MaterialSlot s;
            s.Name = n.attribute("Name").as_string();
            s.SubmeshIndex = n.attribute("Index").as_int(-1);   // missing (old files) = -1
            s.Albedo = StringToVec3(n.attribute("Albedo").as_string(""), s.Albedo);
            s.Metallic = n.attribute("Metallic").as_float(s.Metallic);
            s.Roughness = n.attribute("Roughness").as_float(s.Roughness);
            s.AO = n.attribute("AO").as_float(s.AO);
            s.AlbedoMap = n.attribute("AlbedoMap").as_string();
            s.NormalMap = n.attribute("NormalMap").as_string();
            s.RoughnessMap = n.attribute("RoughnessMap").as_string();
            s.MetallicMap = n.attribute("MetallicMap").as_string();
            s.AOMap = n.attribute("AOMap").as_string();
            s.PackedMetallicRoughness = n.attribute("Packed").as_bool(false);   // missing (old files) = false
            return s;
        }
    }

    ComponentRegistry& ComponentRegistry::Get()
    {
        static ComponentRegistry instance;
        return instance;
    }

    ComponentInfo* ComponentRegistry::Find(const std::string& name)
    {
        for (auto& info : m_Components)
            if (info.Name == name)
                return &info;
        return nullptr;
    }

    ComponentRegistry::ComponentRegistry()
    {
        // The ID is saved as an attribute of the <Entity> node by World itself,
        // so it has no Serialize/Deserialize here.
        Register<IDComponent>("ID", true);

        auto& tag = Register<TagComponent>("Tag", true);
        tag.Serialize = [](Entity e, pugi::xml_node node)
        {
            node.append_attribute("Value") = e.GetComponent<TagComponent>().Tag.c_str();
        };
        tag.Deserialize = [](Entity e, pugi::xml_node node)
        {
            e.GetComponent<TagComponent>().Tag = node.attribute("Value").as_string("Entity");
        };

        auto& transform = Register<TransformComponent>("Transform", true);
        transform.Serialize = [](Entity e, pugi::xml_node node)
        {
            auto& t = e.GetComponent<TransformComponent>();
            node.append_attribute("Position") = Vec3ToString(t.Position).c_str();
            node.append_attribute("Rotation") = Vec3ToString(t.Rotation).c_str();
            node.append_attribute("Scale")    = Vec3ToString(t.Scale).c_str();
        };
        transform.Deserialize = [](Entity e, pugi::xml_node node)
        {
            auto& t = e.GetComponent<TransformComponent>();
            t.Position = StringToVec3(node.attribute("Position").as_string(""), t.Position);
            t.Rotation = StringToVec3(node.attribute("Rotation").as_string(""), t.Rotation);
            t.Scale    = StringToVec3(node.attribute("Scale").as_string(""),    t.Scale);
        };

        auto& camera = Register<CameraComponent>("Camera");
        camera.Serialize = [](Entity e, pugi::xml_node node)
        {
            auto& c = e.GetComponent<CameraComponent>();
            node.append_attribute("Orthographic") = c.Orthographic;
            node.append_attribute("OrthographicSize") = c.OrthographicSize;
            node.append_attribute("FOV") = c.FOV;
            node.append_attribute("Near") = c.Near;
            node.append_attribute("Far") = c.Far;
            node.append_attribute("Primary") = c.Primary;
        };
        camera.Deserialize = [](Entity e, pugi::xml_node node)
        {
            auto& c = e.GetComponent<CameraComponent>();
            c.Orthographic = node.attribute("Orthographic").as_bool(c.Orthographic);
            c.OrthographicSize = node.attribute("OrthographicSize").as_float(c.OrthographicSize);
            c.FOV = node.attribute("FOV").as_float(c.FOV);
            c.Near = node.attribute("Near").as_float(c.Near);
            c.Far = node.attribute("Far").as_float(c.Far);
            c.Primary = node.attribute("Primary").as_bool(c.Primary);
        };

        auto& light = Register<LightComponent>("Light");
        light.Serialize = [](Entity e, pugi::xml_node node)
        {
            auto& l = e.GetComponent<LightComponent>();
            node.append_attribute("Type") = static_cast<int>(l.Type);
            node.append_attribute("Color") = Vec3ToString(l.Color).c_str();
            node.append_attribute("Intensity") = l.Intensity;
            node.append_attribute("Range") = l.Range;
            node.append_attribute("InnerCone") = l.InnerConeAngle;
            node.append_attribute("OuterCone") = l.OuterConeAngle;
            node.append_attribute("CastShadows") = l.CastShadows;
            node.append_attribute("ShadowSettingsVersion") = 4;
            node.append_attribute("ShadowDistance") = l.ShadowDistance;
            node.append_attribute("ShadowBias") = l.ShadowBias;
            node.append_attribute("ShadowNormalBias") = l.ShadowNormalBias;
        };
        light.Deserialize = [](Entity e, pugi::xml_node node)
        {
            auto& l = e.GetComponent<LightComponent>();
            const int type = node.attribute("Type").as_int(static_cast<int>(l.Type));
            l.Type = (type >= 0 && type <= 2) ? static_cast<LightType>(type) : LightType::Point;
            l.Color = StringToVec3(node.attribute("Color").as_string(""), l.Color);
            l.Intensity = node.attribute("Intensity").as_float(l.Intensity);
            l.Range = node.attribute("Range").as_float(l.Range);
            l.InnerConeAngle = node.attribute("InnerCone").as_float(l.InnerConeAngle);
            l.OuterConeAngle = node.attribute("OuterCone").as_float(l.OuterConeAngle);
            const int shadowSettingsVersion = node.attribute("ShadowSettingsVersion").as_int(0);
            if (shadowSettingsVersion >= 2)
                l.CastShadows = node.attribute("CastShadows").as_bool(l.CastShadows);
            else
                l.CastShadows = node.attribute("CastShadows").as_bool(true);
            l.ShadowDistance = node.attribute("ShadowDistance").as_float(l.ShadowDistance);
            l.ShadowBias = shadowSettingsVersion >= 4
                ? node.attribute("ShadowBias").as_float(l.ShadowBias)
                : 0.01f;
            l.ShadowNormalBias = shadowSettingsVersion >= 3
                ? node.attribute("ShadowNormalBias").as_float(l.ShadowNormalBias)
                : 0.2f;
        };

        auto& mesh = Register<MeshComponent>("Mesh");
        mesh.Serialize = [](Entity e, pugi::xml_node node)
        {
            node.append_attribute("Path") = e.GetComponent<MeshComponent>().MeshPath.c_str();
        };
        mesh.Deserialize = [](Entity e, pugi::xml_node node)
        {
            auto& m = e.GetComponent<MeshComponent>();
            const std::string fallbackPath = m.MeshPath;
            m.MeshPath = node.attribute("Path").as_string(fallbackPath.c_str());
        };

        auto& material = Register<MaterialComponent>("Material");
        material.Serialize = [](Entity e, pugi::xml_node node)
        {
            for (const MaterialSlot& slot : e.GetComponent<MaterialComponent>().Slots)
                WriteMaterialSlot(slot, node.append_child("Slot"));
        };
        material.Deserialize = [](Entity e, pugi::xml_node node)
        {
            auto& m = e.GetComponent<MaterialComponent>();
            m.Slots.clear();

            if (node.child("Slot"))
            {
                for (pugi::xml_node slotNode : node.children("Slot"))
                    m.Slots.push_back(ReadMaterialSlot(slotNode));
            }
            else
            {
                // The old format kept the attributes on <Material> itself: one slot, index -1,
                // which applies to every submesh just like it used to.
                m.Slots.push_back(ReadMaterialSlot(node));
            }
        };

        auto& script = Register<ScriptComponent>("Script");
        script.Serialize = [](Entity e, pugi::xml_node node)
        {
            auto& s = e.GetComponent<ScriptComponent>();
            node.append_attribute("Path") = s.ScriptPath.c_str();
            node.append_attribute("Class") = s.ClassName.c_str();
            for (const auto& field : s.ExposedFields)
            {
                pugi::xml_node value = node.append_child("Field");
                value.append_attribute("Name") = field.first.c_str();
                value.append_attribute("Value") = field.second.c_str();
            }
        };
        script.Deserialize = [](Entity e, pugi::xml_node node)
        {
            auto& s = e.GetComponent<ScriptComponent>();
            s.ScriptPath = node.attribute("Path").as_string();
            s.ClassName = node.attribute("Class").as_string();
            s.ExposedFields.clear();
            for (pugi::xml_node value : node.children("Field"))
                s.ExposedFields[value.attribute("Name").as_string()] = value.attribute("Value").as_string();
        };

        auto& animation = Register<AnimationComponent>("Animation");
        animation.Serialize = [](Entity e, pugi::xml_node node)
        {
            auto& a = e.GetComponent<AnimationComponent>();
            node.append_attribute("Clip") = a.ClipIndex;
            node.append_attribute("Speed") = a.Speed;
            node.append_attribute("Loop") = a.Loop;
            node.append_attribute("PlayOnStart") = a.PlayOnStart;
        };
        animation.Deserialize = [](Entity e, pugi::xml_node node)
        {
            auto& a = e.GetComponent<AnimationComponent>();
            a.ClipIndex = node.attribute("Clip").as_int(a.ClipIndex);
            a.Speed = node.attribute("Speed").as_float(a.Speed);
            a.Loop = node.attribute("Loop").as_bool(a.Loop);
            a.PlayOnStart = node.attribute("PlayOnStart").as_bool(a.PlayOnStart);
        };

        auto& collider = Register<ColliderComponent>("Collider");
        collider.Serialize = [](Entity e, pugi::xml_node node)
        {
            for (const ColliderSlot& slot : e.GetComponent<ColliderComponent>().Slots)
                WriteColliderSlot(slot, node.append_child("Slot"));
        };
        collider.Deserialize = [](Entity e, pugi::xml_node node)
        {
            auto& c = e.GetComponent<ColliderComponent>();
            c.Slots.clear();

            if (node.child("Slot"))
            {
                for (pugi::xml_node slotNode : node.children("Slot"))
                    c.Slots.push_back(ReadColliderSlot(slotNode));
            }
            else
            {
                // The first format kept the attributes on <Collider> itself: one shape. Keep reading it.
                c.Slots.push_back(ReadColliderSlot(node));
            }
        };

        auto& rigidBody = Register<RigidBodyComponent>("RigidBody");
        rigidBody.Serialize = [](Entity e, pugi::xml_node node)
        {
            auto& r = e.GetComponent<RigidBodyComponent>();
            node.append_attribute("Type") = static_cast<int>(r.Type);
            node.append_attribute("Mass") = r.Mass;
            node.append_attribute("Friction") = r.Friction;
            node.append_attribute("Restitution") = r.Restitution;
            node.append_attribute("LinearDamping") = r.LinearDamping;
            node.append_attribute("AngularDamping") = r.AngularDamping;
            node.append_attribute("UseGravity") = r.UseGravity;
            node.append_attribute("FixedRotation") = r.FixedRotation;
        };
        rigidBody.Deserialize = [](Entity e, pugi::xml_node node)
        {
            auto& r = e.GetComponent<RigidBodyComponent>();
            const int type = node.attribute("Type").as_int(static_cast<int>(r.Type));
            r.Type = (type >= 0 && type <= 2) ? static_cast<BodyType>(type) : BodyType::Dynamic;
            r.Mass = node.attribute("Mass").as_float(r.Mass);
            r.Friction = node.attribute("Friction").as_float(r.Friction);
            r.Restitution = node.attribute("Restitution").as_float(r.Restitution);
            r.LinearDamping = node.attribute("LinearDamping").as_float(r.LinearDamping);
            r.AngularDamping = node.attribute("AngularDamping").as_float(r.AngularDamping);
            r.UseGravity = node.attribute("UseGravity").as_bool(r.UseGravity);
            r.FixedRotation = node.attribute("FixedRotation").as_bool(r.FixedRotation);
        };

        auto& audio = Register<AudioSourceComponent>("Audio Source");
        audio.Serialize = [](Entity e, pugi::xml_node node)
        {
            const auto& a = e.GetComponent<AudioSourceComponent>();
            node.append_attribute("Path") = a.AudioPath.c_str();
            node.append_attribute("Volume") = a.Volume;
            node.append_attribute("Pitch") = a.Pitch;
            node.append_attribute("Looping") = a.Looping;
            node.append_attribute("PlayOnStart") = a.PlayOnStart;
            node.append_attribute("Spatial") = a.Spatial;
            node.append_attribute("MinDistance") = a.MinDistance;
            node.append_attribute("MaxDistance") = a.MaxDistance;
        };
        audio.Deserialize = [](Entity e, pugi::xml_node node)
        {
            auto& a = e.GetComponent<AudioSourceComponent>();
            a.AudioPath = node.attribute("Path").as_string(a.AudioPath.c_str());
            a.Volume = node.attribute("Volume").as_float(a.Volume);
            a.Pitch = node.attribute("Pitch").as_float(a.Pitch);
            a.Looping = node.attribute("Looping").as_bool(a.Looping);
            a.PlayOnStart = node.attribute("PlayOnStart").as_bool(a.PlayOnStart);
            a.Spatial = node.attribute("Spatial").as_bool(a.Spatial);
            a.MinDistance = node.attribute("MinDistance").as_float(a.MinDistance);
            a.MaxDistance = node.attribute("MaxDistance").as_float(a.MaxDistance);
        };

        auto& sprite = Register<SpriteComponent>("Sprite");
        sprite.Serialize = [](Entity e, pugi::xml_node node)
        {
            auto& s = e.GetComponent<SpriteComponent>();
            node.append_attribute("Texture") = s.TexturePath.c_str();
            node.append_attribute("Color") = Vec4ToString(s.Color).c_str();
            node.append_attribute("PixelsPerUnit") = s.PixelsPerUnit;
            node.append_attribute("FlipX") = s.FlipX;
            node.append_attribute("FlipY") = s.FlipY;
            node.append_attribute("PixelArt") = s.PixelArt;
            node.append_attribute("SortingOrder") = s.SortingOrder;
        };
        sprite.Deserialize = [](Entity e, pugi::xml_node node)
        {
            auto& s = e.GetComponent<SpriteComponent>();
            s.TexturePath = node.attribute("Texture").as_string();
            s.Color = StringToVec4(node.attribute("Color").as_string(""), s.Color);
            s.PixelsPerUnit = node.attribute("PixelsPerUnit").as_float(s.PixelsPerUnit);
            s.FlipX = node.attribute("FlipX").as_bool(s.FlipX);
            s.FlipY = node.attribute("FlipY").as_bool(s.FlipY);
            s.PixelArt = node.attribute("PixelArt").as_bool(s.PixelArt);
            s.SortingOrder = node.attribute("SortingOrder").as_int(s.SortingOrder);
        };

        auto& aiController = Register<AIControllerComponent>("AI Controller", false, "AIController");
        aiController.Serialize = [](Entity e, pugi::xml_node node)
        {
            auto& a = e.GetComponent<AIControllerComponent>();
            node.append_attribute("ControlledEntity") = static_cast<unsigned long long>(a.ControlledEntityID);
            node.append_attribute("BehaviorTreePath") = a.BehaviorTreePath.c_str();
        };
        aiController.Deserialize = [](Entity e, pugi::xml_node node)
        {
            auto& a = e.GetComponent<AIControllerComponent>();
            a.ControlledEntityID = node.attribute("ControlledEntity").as_ullong(a.ControlledEntityID);
            a.BehaviorTreePath = node.attribute("BehaviorTreePath").as_string(a.BehaviorTreePath.c_str());
        };
    }
}
