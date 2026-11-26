#include "gltf_loader.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>
#include <utility>

#if defined(__ANDROID__)
#include <android/asset_manager.h>
#endif

namespace misfits {

namespace {

constexpr uint32_t kGlbMagic = 0x46546C67u;
constexpr uint32_t kJsonChunk = 0x4E4F534Au;
constexpr uint32_t kBinChunk = 0x004E4942u;

uint32_t readU32(const uint8_t* data) {
    return static_cast<uint32_t>(data[0]) |
           (static_cast<uint32_t>(data[1]) << 8u) |
           (static_cast<uint32_t>(data[2]) << 16u) |
           (static_cast<uint32_t>(data[3]) << 24u);
}

struct JsonValue {
    enum class Type { Null, Boolean, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolean = false;
    double number = 0.0;
    std::string string;
    std::vector<JsonValue> array;
    std::map<std::string, JsonValue, std::less<>> object;

    const JsonValue* get(std::string_view key) const {
        if (type != Type::Object) return nullptr;
        auto it = object.find(key);
        return it == object.end() ? nullptr : &it->second;
    }

    const JsonValue* at(size_t index) const {
        return type == Type::Array && index < array.size() ? &array[index] : nullptr;
    }

    int32_t intOr(int32_t fallback) const {
        if (type != Type::Number || number < static_cast<double>(std::numeric_limits<int32_t>::min()) ||
            number > static_cast<double>(std::numeric_limits<int32_t>::max())) {
            return fallback;
        }
        return static_cast<int32_t>(number);
    }

    float floatOr(float fallback) const {
        if (type != Type::Number || !std::isfinite(number)) return fallback;
        return static_cast<float>(number);
    }
};

class JsonParser {
public:
    JsonParser(const char* begin, const char* end) : cursor_(begin), end_(end) {}

    bool parse(JsonValue& out, std::string& error) {
        skipWhitespace();
        if (!parseValue(out, 0, error)) return false;
        skipWhitespace();
        while (cursor_ < end_ && *cursor_ == '\0') ++cursor_;
        if (cursor_ != end_) {
            error = "unexpected trailing JSON data";
            return false;
        }
        return true;
    }

private:
    const char* cursor_;
    const char* end_;

    void skipWhitespace() {
        while (cursor_ < end_ &&
               (*cursor_ == ' ' || *cursor_ == '\t' || *cursor_ == '\r' || *cursor_ == '\n')) {
            ++cursor_;
        }
    }

    bool consume(char c) {
        if (cursor_ >= end_ || *cursor_ != c) return false;
        ++cursor_;
        return true;
    }

    bool parseValue(JsonValue& out, unsigned depth, std::string& error) {
        if (depth > 64) {
            error = "JSON nesting exceeds 64 levels";
            return false;
        }
        skipWhitespace();
        if (cursor_ >= end_) {
            error = "unexpected end of JSON";
            return false;
        }
        if (*cursor_ == '{') return parseObject(out, depth + 1, error);
        if (*cursor_ == '[') return parseArray(out, depth + 1, error);
        if (*cursor_ == '"') {
            out.type = JsonValue::Type::String;
            return parseString(out.string, error);
        }
        if (*cursor_ == '-' || (*cursor_ >= '0' && *cursor_ <= '9')) return parseNumber(out, error);
        if (matchLiteral("true")) {
            out.type = JsonValue::Type::Boolean;
            out.boolean = true;
            return true;
        }
        if (matchLiteral("false")) {
            out.type = JsonValue::Type::Boolean;
            out.boolean = false;
            return true;
        }
        if (matchLiteral("null")) {
            out.type = JsonValue::Type::Null;
            return true;
        }
        error = "invalid JSON token";
        return false;
    }

    bool matchLiteral(const char* literal) {
        const size_t length = std::strlen(literal);
        if (static_cast<size_t>(end_ - cursor_) < length ||
            std::memcmp(cursor_, literal, length) != 0) {
            return false;
        }
        cursor_ += length;
        return true;
    }

    bool parseString(std::string& out, std::string& error) {
        if (!consume('"')) return false;
        out.clear();
        while (cursor_ < end_) {
            const unsigned char c = static_cast<unsigned char>(*cursor_++);
            if (c == '"') return true;
            if (c < 0x20) {
                error = "control character in JSON string";
                return false;
            }
            if (c != '\\') {
                out.push_back(static_cast<char>(c));
                continue;
            }
            if (cursor_ >= end_) {
                error = "truncated JSON escape";
                return false;
            }
            const char escaped = *cursor_++;
            switch (escaped) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    if (end_ - cursor_ < 4) {
                        error = "truncated JSON unicode escape";
                        return false;
                    }
                    unsigned value = 0;
                    for (int i = 0; i < 4; ++i) {
                        const char hex = *cursor_++;
                        value <<= 4u;
                        if (hex >= '0' && hex <= '9') value |= static_cast<unsigned>(hex - '0');
                        else if (hex >= 'a' && hex <= 'f') value |= static_cast<unsigned>(hex - 'a' + 10);
                        else if (hex >= 'A' && hex <= 'F') value |= static_cast<unsigned>(hex - 'A' + 10);
                        else {
                            error = "invalid JSON unicode escape";
                            return false;
                        }
                    }
                    if (value <= 0x7Fu) out.push_back(static_cast<char>(value));
                    else if (value <= 0x7FFu) {
                        out.push_back(static_cast<char>(0xC0u | (value >> 6u)));
                        out.push_back(static_cast<char>(0x80u | (value & 0x3Fu)));
                    } else {
                        out.push_back(static_cast<char>(0xE0u | (value >> 12u)));
                        out.push_back(static_cast<char>(0x80u | ((value >> 6u) & 0x3Fu)));
                        out.push_back(static_cast<char>(0x80u | (value & 0x3Fu)));
                    }
                    break;
                }
                default:
                    error = "invalid JSON escape";
                    return false;
            }
        }
        error = "unterminated JSON string";
        return false;
    }

    bool parseNumber(JsonValue& out, std::string& error) {
        const char* begin = cursor_;
        if (*cursor_ == '-') ++cursor_;
        if (cursor_ >= end_) return false;
        if (*cursor_ == '0') ++cursor_;
        else {
            if (*cursor_ < '1' || *cursor_ > '9') return false;
            while (cursor_ < end_ && *cursor_ >= '0' && *cursor_ <= '9') ++cursor_;
        }
        if (cursor_ < end_ && *cursor_ == '.') {
            ++cursor_;
            if (cursor_ >= end_ || *cursor_ < '0' || *cursor_ > '9') return false;
            while (cursor_ < end_ && *cursor_ >= '0' && *cursor_ <= '9') ++cursor_;
        }
        if (cursor_ < end_ && (*cursor_ == 'e' || *cursor_ == 'E')) {
            ++cursor_;
            if (cursor_ < end_ && (*cursor_ == '+' || *cursor_ == '-')) ++cursor_;
            if (cursor_ >= end_ || *cursor_ < '0' || *cursor_ > '9') return false;
            while (cursor_ < end_ && *cursor_ >= '0' && *cursor_ <= '9') ++cursor_;
        }
        std::string token(begin, cursor_);
        char* tokenEnd = nullptr;
        const double value = std::strtod(token.c_str(), &tokenEnd);
        if (!tokenEnd || tokenEnd != token.c_str() + token.size() || !std::isfinite(value)) {
            error = "invalid JSON number";
            return false;
        }
        out.type = JsonValue::Type::Number;
        out.number = value;
        return true;
    }

    bool parseArray(JsonValue& out, unsigned depth, std::string& error) {
        consume('[');
        out.type = JsonValue::Type::Array;
        skipWhitespace();
        if (consume(']')) return true;
        while (cursor_ < end_) {
            JsonValue value;
            if (!parseValue(value, depth, error)) return false;
            out.array.push_back(std::move(value));
            skipWhitespace();
            if (consume(']')) return true;
            if (!consume(',')) {
                error = "expected comma in JSON array";
                return false;
            }
        }
        error = "unterminated JSON array";
        return false;
    }

    bool parseObject(JsonValue& out, unsigned depth, std::string& error) {
        consume('{');
        out.type = JsonValue::Type::Object;
        skipWhitespace();
        if (consume('}')) return true;
        while (cursor_ < end_) {
            skipWhitespace();
            std::string key;
            if (!parseString(key, error)) return false;
            skipWhitespace();
            if (!consume(':')) {
                error = "expected colon in JSON object";
                return false;
            }
            JsonValue value;
            if (!parseValue(value, depth, error)) return false;
            out.object.emplace(std::move(key), std::move(value));
            skipWhitespace();
            if (consume('}')) return true;
            if (!consume(',')) {
                error = "expected comma in JSON object";
                return false;
            }
        }
        error = "unterminated JSON object";
        return false;
    }
};

const JsonValue* member(const JsonValue* object, std::string_view key) {
    return object ? object->get(key) : nullptr;
}

int32_t intMember(const JsonValue* object, std::string_view key, int32_t fallback = -1) {
    const JsonValue* value = member(object, key);
    return value ? value->intOr(fallback) : fallback;
}

float floatMember(const JsonValue* object, std::string_view key, float fallback) {
    const JsonValue* value = member(object, key);
    return value ? value->floatOr(fallback) : fallback;
}

std::string stringMember(const JsonValue* object, std::string_view key) {
    const JsonValue* value = member(object, key);
    return value && value->type == JsonValue::Type::String ? value->string : std::string{};
}

struct BufferView {
    size_t offset = 0;
    size_t length = 0;
    size_t stride = 0;
};

struct Accessor {
    int32_t view = -1;
    size_t offset = 0;
    size_t count = 0;
    uint32_t componentType = 0;
    uint32_t components = 0;
    bool normalized = false;
};

uint32_t componentCount(const std::string& type) {
    if (type == "SCALAR") return 1;
    if (type == "VEC2") return 2;
    if (type == "VEC3") return 3;
    if (type == "VEC4") return 4;
    if (type == "MAT4") return 16;
    return 0;
}

size_t componentSize(uint32_t componentType) {
    switch (componentType) {
        case 5120:
        case 5121: return 1;
        case 5122:
        case 5123: return 2;
        case 5125:
        case 5126: return 4;
        default: return 0;
    }
}

bool parseBufferViews(const JsonValue& root, std::vector<BufferView>& out, size_t binarySize) {
    const JsonValue* views = root.get("bufferViews");
    if (!views || views->type != JsonValue::Type::Array) return false;
    out.reserve(views->array.size());
    for (const JsonValue& entry : views->array) {
        const int32_t offset = std::max(0, intMember(&entry, "byteOffset", 0));
        const int32_t length = intMember(&entry, "byteLength", -1);
        const int32_t stride = std::max(0, intMember(&entry, "byteStride", 0));
        if (length < 0 || static_cast<size_t>(offset) > binarySize ||
            static_cast<size_t>(length) > binarySize - static_cast<size_t>(offset)) {
            return false;
        }
        out.push_back({
            static_cast<size_t>(offset),
            static_cast<size_t>(length),
            static_cast<size_t>(stride)
        });
    }
    return true;
}

bool parseAccessors(const JsonValue& root, std::vector<Accessor>& out) {
    const JsonValue* accessors = root.get("accessors");
    if (!accessors || accessors->type != JsonValue::Type::Array) return false;
    out.reserve(accessors->array.size());
    for (const JsonValue& entry : accessors->array) {
        const int32_t view = intMember(&entry, "bufferView");
        const int32_t offset = std::max(0, intMember(&entry, "byteOffset", 0));
        const int32_t count = intMember(&entry, "count");
        const int32_t component = intMember(&entry, "componentType");
        const uint32_t components = componentCount(stringMember(&entry, "type"));
        const JsonValue* normalizedValue = entry.get("normalized");
        const bool normalized = normalizedValue &&
                                normalizedValue->type == JsonValue::Type::Boolean &&
                                normalizedValue->boolean;
        if (view < 0 || count < 0 || componentSize(static_cast<uint32_t>(component)) == 0 ||
            components == 0) {
            return false;
        }
        out.push_back({
            view,
            static_cast<size_t>(offset),
            static_cast<size_t>(count),
            static_cast<uint32_t>(component),
            components,
            normalized
        });
    }
    return true;
}

bool locateElement(
    const std::vector<BufferView>& views,
    const Accessor& accessor,
    size_t index,
    const uint8_t* binary,
    size_t binarySize,
    const uint8_t*& out
) {
    if (accessor.view < 0 || static_cast<size_t>(accessor.view) >= views.size() ||
        index >= accessor.count) {
        return false;
    }
    const BufferView& view = views[static_cast<size_t>(accessor.view)];
    const size_t packedSize = componentSize(accessor.componentType) * accessor.components;
    const size_t stride = view.stride == 0 ? packedSize : view.stride;
    if (stride < packedSize || index > (std::numeric_limits<size_t>::max() - accessor.offset) / stride) {
        return false;
    }
    const size_t relative = accessor.offset + index * stride;
    if (relative > view.length || packedSize > view.length - relative) return false;
    const size_t absolute = view.offset + relative;
    if (absolute > binarySize || packedSize > binarySize - absolute) return false;
    out = binary + absolute;
    return true;
}

double readComponent(const uint8_t* data, uint32_t type, bool normalized) {
    switch (type) {
        case 5120: {
            int8_t value = 0;
            std::memcpy(&value, data, sizeof(value));
            return normalized ? std::max(-1.0, static_cast<double>(value) / 127.0) : value;
        }
        case 5121: {
            uint8_t value = *data;
            return normalized ? static_cast<double>(value) / 255.0 : value;
        }
        case 5122: {
            int16_t value = 0;
            std::memcpy(&value, data, sizeof(value));
            return normalized ? std::max(-1.0, static_cast<double>(value) / 32767.0) : value;
        }
        case 5123: {
            uint16_t value = 0;
            std::memcpy(&value, data, sizeof(value));
            return normalized ? static_cast<double>(value) / 65535.0 : value;
        }
        case 5125: {
            uint32_t value = 0;
            std::memcpy(&value, data, sizeof(value));
            return normalized ? static_cast<double>(value) / 4294967295.0 : value;
        }
        case 5126: {
            float value = 0.0f;
            std::memcpy(&value, data, sizeof(value));
            return value;
        }
        default: return 0.0;
    }
}

bool readFloatVector(
    const std::vector<BufferView>& views,
    const std::vector<Accessor>& accessors,
    int32_t accessorIndex,
    size_t element,
    uint32_t requiredComponents,
    const uint8_t* binary,
    size_t binarySize,
    std::array<float, 4>& out
) {
    if (accessorIndex < 0 || static_cast<size_t>(accessorIndex) >= accessors.size()) return false;
    const Accessor& accessor = accessors[static_cast<size_t>(accessorIndex)];
    if (accessor.components < requiredComponents) return false;
    const uint8_t* data = nullptr;
    if (!locateElement(views, accessor, element, binary, binarySize, data)) return false;
    const size_t size = componentSize(accessor.componentType);
    for (uint32_t i = 0; i < requiredComponents; ++i) {
        out[i] = static_cast<float>(readComponent(data + i * size, accessor.componentType, accessor.normalized));
    }
    return true;
}

bool readIndex(
    const std::vector<BufferView>& views,
    const std::vector<Accessor>& accessors,
    int32_t accessorIndex,
    size_t element,
    const uint8_t* binary,
    size_t binarySize,
    uint32_t& out
) {
    if (accessorIndex < 0 || static_cast<size_t>(accessorIndex) >= accessors.size()) return false;
    const Accessor& accessor = accessors[static_cast<size_t>(accessorIndex)];
    if (accessor.components != 1 || (accessor.componentType != 5121 &&
        accessor.componentType != 5123 && accessor.componentType != 5125)) {
        return false;
    }
    const uint8_t* data = nullptr;
    if (!locateElement(views, accessor, element, binary, binarySize, data)) return false;
    out = static_cast<uint32_t>(readComponent(data, accessor.componentType, false));
    return true;
}

int32_t textureIndex(const JsonValue* material, std::string_view key) {
    return intMember(member(material, key), "index", -1);
}

void fail(GlbLoadError& error, GlbLoadErrorCode code, std::string message) {
    error.code = code;
    error.message = std::move(message);
}

} // namespace

bool GlbLoader::loadFromMemory(
    const uint8_t* bytes,
    size_t byteCount,
    GlbAsset& outAsset,
    GlbLoadError& outError
) {
    outAsset = {};
    outError = {};
    if (!bytes || byteCount < 20 || byteCount > kMaximumFileBytes) {
        fail(outError, byteCount > kMaximumFileBytes ? GlbLoadErrorCode::ResourceLimit
                                                     : GlbLoadErrorCode::InvalidHeader,
             "GLB size is invalid");
        return false;
    }
    if (readU32(bytes) != kGlbMagic) {
        fail(outError, GlbLoadErrorCode::InvalidHeader, "GLB magic is invalid");
        return false;
    }
    if (readU32(bytes + 4) != 2u) {
        fail(outError, GlbLoadErrorCode::UnsupportedVersion, "only glTF 2.0 binary files are supported");
        return false;
    }
    const uint32_t declaredLength = readU32(bytes + 8);
    if (declaredLength != byteCount) {
        fail(outError, GlbLoadErrorCode::InvalidHeader, "GLB declared length does not match file size");
        return false;
    }

    const uint8_t* jsonData = nullptr;
    size_t jsonSize = 0;
    const uint8_t* binaryData = nullptr;
    size_t binarySize = 0;
    size_t cursor = 12;
    while (cursor < byteCount) {
        if (byteCount - cursor < 8) {
            fail(outError, GlbLoadErrorCode::InvalidChunk, "truncated GLB chunk header");
            return false;
        }
        const uint32_t chunkSize = readU32(bytes + cursor);
        const uint32_t chunkType = readU32(bytes + cursor + 4);
        cursor += 8;
        if (chunkSize > byteCount - cursor) {
            fail(outError, GlbLoadErrorCode::InvalidChunk, "GLB chunk exceeds file boundary");
            return false;
        }
        if (chunkType == kJsonChunk && !jsonData) {
            jsonData = bytes + cursor;
            jsonSize = chunkSize;
        } else if (chunkType == kBinChunk && !binaryData) {
            binaryData = bytes + cursor;
            binarySize = chunkSize;
        }
        cursor += chunkSize;
    }
    if (!jsonData || !binaryData) {
        fail(outError, GlbLoadErrorCode::MissingBuffer, "GLB requires JSON and BIN chunks");
        return false;
    }

    JsonValue root;
    std::string jsonError;
    JsonParser parser(reinterpret_cast<const char*>(jsonData),
                      reinterpret_cast<const char*>(jsonData + jsonSize));
    if (!parser.parse(root, jsonError) || root.type != JsonValue::Type::Object) {
        fail(outError, GlbLoadErrorCode::InvalidJson, std::move(jsonError));
        return false;
    }

    const JsonValue* buffers = root.get("buffers");
    if (!buffers || buffers->type != JsonValue::Type::Array || buffers->array.empty() ||
        intMember(buffers->at(0), "byteLength", -1) < 0 ||
        static_cast<size_t>(intMember(buffers->at(0), "byteLength", 0)) > binarySize) {
        fail(outError, GlbLoadErrorCode::MissingBuffer, "GLB buffer declaration is invalid");
        return false;
    }

    std::vector<BufferView> views;
    std::vector<Accessor> accessors;
    if (!parseBufferViews(root, views, binarySize) || !parseAccessors(root, accessors)) {
        fail(outError, GlbLoadErrorCode::InvalidAccessor, "GLB buffer views or accessors are invalid");
        return false;
    }

    if (const JsonValue* materials = root.get("materials");
        materials && materials->type == JsonValue::Type::Array) {
        outAsset.materials.reserve(materials->array.size());
        for (const JsonValue& source : materials->array) {
            GlbMaterial material;
            material.name = stringMember(&source, "name");
            const JsonValue* pbr = source.get("pbrMetallicRoughness");
            material.metallicFactor = floatMember(pbr, "metallicFactor", 1.0f);
            material.roughnessFactor = floatMember(pbr, "roughnessFactor", 1.0f);
            if (const JsonValue* factor = member(pbr, "baseColorFactor");
                factor && factor->type == JsonValue::Type::Array && factor->array.size() >= 4) {
                material.baseColorFactor = {
                    factor->array[0].floatOr(1.0f),
                    factor->array[1].floatOr(1.0f),
                    factor->array[2].floatOr(1.0f),
                    factor->array[3].floatOr(1.0f)
                };
            }
            if (const JsonValue* emissive = source.get("emissiveFactor");
                emissive && emissive->type == JsonValue::Type::Array && emissive->array.size() >= 3) {
                material.emissiveFactor = {
                    emissive->array[0].floatOr(0.0f),
                    emissive->array[1].floatOr(0.0f),
                    emissive->array[2].floatOr(0.0f)
                };
            }
            material.baseColorTexture = textureIndex(pbr, "baseColorTexture");
            material.metallicRoughnessTexture = textureIndex(pbr, "metallicRoughnessTexture");
            material.normalTexture = textureIndex(&source, "normalTexture");
            material.occlusionTexture = textureIndex(&source, "occlusionTexture");
            material.emissiveTexture = textureIndex(&source, "emissiveTexture");
            outAsset.materials.push_back(std::move(material));
        }
    }

    const JsonValue* meshes = root.get("meshes");
    if (!meshes || meshes->type != JsonValue::Type::Array) {
        fail(outError, GlbLoadErrorCode::UnsupportedPrimitive, "GLB has no meshes");
        return false;
    }
    for (const JsonValue& meshSource : meshes->array) {
        const JsonValue* primitives = meshSource.get("primitives");
        if (!primitives || primitives->type != JsonValue::Type::Array) continue;
        for (const JsonValue& primitive : primitives->array) {
            if (intMember(&primitive, "mode", 4) != 4) continue;
            const JsonValue* attributes = primitive.get("attributes");
            const int32_t positionAccessor = intMember(attributes, "POSITION");
            if (positionAccessor < 0 || static_cast<size_t>(positionAccessor) >= accessors.size()) {
                fail(outError, GlbLoadErrorCode::InvalidAccessor, "primitive position accessor is invalid");
                return false;
            }
            const int32_t normalAccessor = intMember(attributes, "NORMAL");
            const int32_t uvAccessor = intMember(attributes, "TEXCOORD_0");
            const int32_t indexAccessor = intMember(&primitive, "indices");
            const Accessor& positions = accessors[static_cast<size_t>(positionAccessor)];
            if (positions.count > kMaximumVertices) {
                fail(outError, GlbLoadErrorCode::ResourceLimit, "primitive exceeds vertex budget");
                return false;
            }

            GlbMesh mesh;
            mesh.name = stringMember(&meshSource, "name");
            mesh.materialIndex = intMember(&primitive, "material");
            Color4 baseColor{1.0f, 1.0f, 1.0f, 1.0f};
            if (mesh.materialIndex >= 0 &&
                static_cast<size_t>(mesh.materialIndex) < outAsset.materials.size()) {
                baseColor = outAsset.materials[static_cast<size_t>(mesh.materialIndex)].baseColorFactor;
            }
            mesh.geometry.vertices.reserve(positions.count);
            for (size_t vertexIndex = 0; vertexIndex < positions.count; ++vertexIndex) {
                std::array<float, 4> position{};
                std::array<float, 4> normal{0.0f, 1.0f, 0.0f, 0.0f};
                std::array<float, 4> uv{};
                if (!readFloatVector(views, accessors, positionAccessor, vertexIndex, 3,
                                     binaryData, binarySize, position)) {
                    fail(outError, GlbLoadErrorCode::InvalidAccessor, "position data is out of range");
                    return false;
                }
                if (normalAccessor >= 0 &&
                    !readFloatVector(views, accessors, normalAccessor, vertexIndex, 3,
                                     binaryData, binarySize, normal)) {
                    fail(outError, GlbLoadErrorCode::InvalidAccessor, "normal data is out of range");
                    return false;
                }
                if (uvAccessor >= 0 &&
                    !readFloatVector(views, accessors, uvAccessor, vertexIndex, 2,
                                     binaryData, binarySize, uv)) {
                    fail(outError, GlbLoadErrorCode::InvalidAccessor, "UV data is out of range");
                    return false;
                }
                mesh.geometry.vertices.push_back({
                    {position[0], position[1], position[2]},
                    Vec3{normal[0], normal[1], normal[2]}.normalized(),
                    baseColor,
                    {uv[0], uv[1]},
                    0
                });
            }

            if (indexAccessor >= 0) {
                if (static_cast<size_t>(indexAccessor) >= accessors.size()) {
                    fail(outError, GlbLoadErrorCode::InvalidAccessor, "index accessor is invalid");
                    return false;
                }
                const Accessor& indices = accessors[static_cast<size_t>(indexAccessor)];
                mesh.geometry.indices.reserve(indices.count);
                for (size_t index = 0; index < indices.count; ++index) {
                    uint32_t value = 0;
                    if (!readIndex(views, accessors, indexAccessor, index, binaryData, binarySize, value) ||
                        value >= positions.count) {
                        fail(outError, GlbLoadErrorCode::InvalidAccessor, "index data is invalid");
                        return false;
                    }
                    mesh.geometry.indices.push_back(value);
                }
            } else {
                mesh.geometry.indices.reserve(positions.count);
                for (uint32_t index = 0; index < positions.count; ++index) {
                    mesh.geometry.indices.push_back(index);
                }
            }
            outAsset.totalTriangleCount += static_cast<uint32_t>(mesh.geometry.triangleCount());
            outAsset.meshes.push_back(std::move(mesh));
        }
    }

    const JsonValue* images = root.get("images");
    const JsonValue* skins = root.get("skins");
    const JsonValue* animations = root.get("animations");
    outAsset.embeddedImageCount = images && images->type == JsonValue::Type::Array
        ? static_cast<uint32_t>(images->array.size()) : 0;
    outAsset.skinCount = skins && skins->type == JsonValue::Type::Array
        ? static_cast<uint32_t>(skins->array.size()) : 0;
    outAsset.animationCount = animations && animations->type == JsonValue::Type::Array
        ? static_cast<uint32_t>(animations->array.size()) : 0;

    if (outAsset.meshes.empty()) {
        fail(outError, GlbLoadErrorCode::UnsupportedPrimitive, "GLB contains no triangle primitives");
        return false;
    }
    return true;
}

bool GlbLoader::loadFromFile(
    const std::string& path,
    GlbAsset& outAsset,
    GlbLoadError& outError
) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) {
        fail(outError, GlbLoadErrorCode::Io, "unable to open GLB file");
        return false;
    }
    const std::streamsize size = input.tellg();
    if (size <= 0 || static_cast<size_t>(size) > kMaximumFileBytes) {
        fail(outError, GlbLoadErrorCode::ResourceLimit, "GLB file size is invalid");
        return false;
    }
    input.seekg(0, std::ios::beg);
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    if (!input.read(reinterpret_cast<char*>(bytes.data()), size)) {
        fail(outError, GlbLoadErrorCode::Io, "unable to read complete GLB file");
        return false;
    }
    return loadFromMemory(bytes.data(), bytes.size(), outAsset, outError);
}

#if defined(__ANDROID__)
bool GlbLoader::loadFromAndroidAsset(
    AAssetManager* manager,
    const std::string& assetPath,
    GlbAsset& outAsset,
    GlbLoadError& outError
) {
    if (!manager) {
        fail(outError, GlbLoadErrorCode::Io, "Android asset manager is null");
        return false;
    }
    AAsset* asset = AAssetManager_open(manager, assetPath.c_str(), AASSET_MODE_BUFFER);
    if (!asset) {
        fail(outError, GlbLoadErrorCode::Io, "unable to open Android GLB asset");
        return false;
    }
    const off_t length = AAsset_getLength(asset);
    const void* data = AAsset_getBuffer(asset);
    const bool validSize = length > 0 && static_cast<size_t>(length) <= kMaximumFileBytes;
    bool result = false;
    if (validSize && data) {
        result = loadFromMemory(static_cast<const uint8_t*>(data), static_cast<size_t>(length),
                                outAsset, outError);
    } else {
        fail(outError, validSize ? GlbLoadErrorCode::Io : GlbLoadErrorCode::ResourceLimit,
             "Android GLB asset is unavailable or too large");
    }
    AAsset_close(asset);
    return result;
}
#endif

} // namespace misfits
