#ifndef TERRAIN_H
#define TERRAIN_H

#include <SceneObject.h>
#include <Texture.h>

#include <vector>

namespace OM3D {

class Terrain : NonCopyable {

    public:
        Terrain(float size, u32 resolution);

        float size() const;

        float height(glm::vec2 xz) const;
        glm::vec2 height_range(glm::vec2 min, glm::vec2 max) const;

        const Texture& heightmap() const;

        SceneObject create_object() const;

    private:
        float texel(u32 x, u32 y) const;
        glm::vec2 to_texel(glm::vec2 xz) const;

        float _size = 0.0f;
        u32 _resolution = 0;
        std::vector<float> _heights;
        Texture _heightmap;
};

}

#endif // TERRAIN_H
