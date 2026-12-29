#ifndef LIMBS_H
#define LIMBS_H

#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

/*
Turning bones, for HorsePose and GauchoPose. Everything looks towards -z.
*/
namespace Limbs {
    // Around the axis to the right. A leg that hangs down swings forwards with positive angles, and the
    // nose goes up
    inline glm::mat3 aroundX(float a){
        const float s = std::sin(a), c = std::cos(a);
        return glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, c, s), glm::vec3(0, -s, c));
    }
    inline glm::mat3 aroundY(float a){
        const float s = std::sin(a), c = std::cos(a);
        return glm::mat3(glm::vec3(c, 0, -s), glm::vec3(0, 1, 0), glm::vec3(s, 0, c));
    }
    inline glm::mat3 aroundZ(float a){
        const float s = std::sin(a), c = std::cos(a);
        return glm::mat3(glm::vec3(c, s, 0), glm::vec3(-s, c, 0), glm::vec3(0, 0, 1));
    }

    // the shortest way from one direction to another
    inline glm::mat3 turning(glm::vec3 from, glm::vec3 to){
        from = glm::normalize(from);
        to = glm::normalize(to);
        const glm::vec3 v = glm::cross(from, to);
        const glm::mat3 k(glm::vec3(0, v.z, -v.y), glm::vec3(-v.z, 0, v.x), glm::vec3(v.y, -v.x, 0));
        return glm::mat3(1.0f) + k + k * k / std::max(1.0f + glm::dot(from, to), 1e-3f);
    }

    // A limb of two parts, from a0 over b0 to c0. It is turned so that it goes from a to c, or as far as it can,
    // and its middle joint points towards out
    struct Limb{ glm::vec3 middle, end; glm::mat3 upper, lower; };
    inline Limb reachOut(glm::vec3 a0, glm::vec3 b0, glm::vec3 c0, glm::vec3 a, glm::vec3 c, glm::vec3 towards){
        using glm::vec3;
        const float ab = glm::distance(a0, b0), bc = glm::distance(b0, c0);
        vec3 way = c - a;
        float d = glm::length(way);
        const float longest = (ab + bc) * 0.999f;
        if (d > longest){ way *= longest / d; d = longest; }
        d = std::max(d, std::fabs(ab - bc) * 1.01f + 1e-4f);
        const vec3 dir = glm::normalize(way), dir0 = glm::normalize(c0 - a0);
        auto off = [](vec3 v, vec3 axis){ return v - axis * glm::dot(v, axis); };
        const vec3 out0 = glm::normalize(off(b0 - a0, dir0));
        const vec3 out = glm::normalize(off(towards, dir) + 1e-5f);
        const float along = (d * d + ab * ab - bc * bc) / (2.0f * d);
        Limb l;
        l.middle = a + dir * along + out * std::sqrt(std::max(ab * ab - along * along, 0.0f));
        l.end = a + dir * d;
        auto basis = [](vec3 along, vec3 out){
            along = glm::normalize(along);
            const vec3 across = glm::normalize(glm::cross(along, out));
            return glm::mat3(along, across, glm::cross(across, along));
        };
        const vec3 axis0 = glm::cross(dir0, out0), axis = glm::cross(dir, out); // of the bending joint
        auto turn = [&](vec3 from, vec3 to){ return basis(to, axis) * glm::transpose(basis(from, axis0)); };
        l.upper = turn(b0 - a0, l.middle - a);
        l.lower = turn(c0 - b0, l.end - l.middle);
        return l;
    }

    // the middle joint stays on its side of the body
    inline Limb reach(glm::vec3 a0, glm::vec3 b0, glm::vec3 c0, glm::vec3 a, glm::vec3 c, const glm::mat3& body){
        const glm::vec3 dir0 = glm::normalize(c0 - a0);
        return reachOut(a0, b0, c0, a, c, body * glm::normalize((b0 - a0) - dir0 * glm::dot(b0 - a0, dir0)));
    }
}

#endif
