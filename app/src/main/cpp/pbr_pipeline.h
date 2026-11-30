#pragma once

#include <string>

namespace misfits {

struct PbrPipelineSettings {
    int glesMajor = 3;
    int glesMinor = 2;
    int msaaSamples = 4;
    int shadowMapResolution = 2048;
    int dualKawasePasses = 3;
    bool acesTonemapping = true;
    bool splitSumIbl = true;
    bool contactAmbientOcclusion = true;
};

class PbrPipelineContract {
public:
    static PbrPipelineSettings quest3Defaults();
    static const std::string& vertexShaderSource();
    static const std::string& fragmentShaderSource();
    static const std::string& shadowVertexShaderSource();
    static const std::string& bloomShaderSource();
    static const std::string& tonemapShaderSource();
};

} // namespace misfits
