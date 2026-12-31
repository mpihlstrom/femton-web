#pragma once
#include <fstream>
#include <stdexcept>

struct VideoParams {
    int width, height, nodes;
    int retention = 0, refract = 0, expansion = 0;
    int luma = 0, crossings = 0, correction = 0;
    int density = 1, coherence = 0, motionOnly = 0;
    double motionFloor = 0, voteWeight = .15;
    int unified = 0, veto = 0, changedOnly = 0, points = 0, nodeSplit = 0;
    VideoParams() {
        std::ifstream in("params.txt");
        int reserved; // Keep existing params.txt files readable.
        if (!(in >> width >> height >> nodes >> reserved) || width < 32 || height < 32 || width > 2048 ||
            height > 2048 || nodes < 16 || nodes > 20000)
            throw std::runtime_error("invalid video parameters");
        std::string fps, start, duration, crop;
        if (in >> fps >> start >> duration >> crop >> retention)
            if (retention < 0 || retention > 100)
                throw std::runtime_error("invalid retention");
        if ((in >> refract) && (refract < 0 || refract > 7))
            throw std::runtime_error("invalid refract mode");
        if ((in >> expansion) &&
            (expansion < 0 || expansion > 100 || expansion > nodes / 2 || (expansion && !refract)))
            throw std::runtime_error("invalid temporary expansion");
        if ((in >> luma) && (!(in >> crossings >> correction) || luma < 0 || luma > 95 || crossings < 0 ||
                             crossings > 1 || correction < 0 || correction > 5))
            throw std::runtime_error("invalid motion experiments");
        // Retain the retired field so older runs can still be rendered.
        if ((in >> reserved) && (!(in >> density >> coherence) ||
            density < 1 || density > 4 || coherence < 0 || coherence > 90 ||
            (refract != 7 && (density != 1 || coherence))))
            throw std::runtime_error("invalid motion history");
        if ((in >> motionOnly) && (motionOnly < 0 || motionOnly > 1 || (motionOnly && refract != 7)))
            throw std::runtime_error("invalid diagonal mode");
        if ((in >> motionFloor) && (motionFloor < 0 || (motionFloor && refract != 7)))
            throw std::runtime_error("invalid KDDT floor");
        if ((in >> unified) && (!(in >> voteWeight >> veto >> changedOnly) ||
            unified < 0 || unified > 1 || voteWeight < 0 || voteWeight > 10 ||
            veto < 0 || veto > 1 || changedOnly < 0 || changedOnly > 1 ||
            (refract != 7 && (unified || veto || changedOnly)) || (motionOnly && veto)))
            throw std::runtime_error("invalid attribute settings");
        if ((in >> points) && (points < 0 || points > 1 || (points && refract != 7)))
            throw std::runtime_error("invalid velocity observations");
        if ((in >> nodeSplit) && (nodeSplit < 0 || nodeSplit > 2 || (nodeSplit && (!unified || refract != 7))))
            throw std::runtime_error("invalid node split");
    }
};
