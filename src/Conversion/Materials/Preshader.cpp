#include "Conversion/Materials/Preshader.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <map>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <utility>

#include "Engine/Source/Runtime/Engine/Shader/Preshader.h"

namespace ue5parse::conversion {
namespace {

using Vector = std::vector<ExprId>;
using Stack = std::vector<Vector>;
using enum runtime::EPreshaderOpcode;

class Preshader {
public:
    Preshader(ExpressionGraph& graph, const MaterialData& data, Warnings& warnings) : graph(graph), data(data), warnings(warnings), code(data.preshaderCode) {}

    std::vector<ExprId> buffer() {
        std::vector<ExprId> words;
        BoolWords boolWords;
        const runtime::FUniformExpressionSet* expressions = data.uniformExpressions;
        //! UE 5.6 and later copy a numeric parameter that the new material translator reads unchanged into the buffer before the preshaders run.
        if (expressions != nullptr)
            for (const runtime::FMaterialUniformParameterEvaluation& evaluation : expressions->UniformParameterEvaluations) {
                if (evaluation.ParameterIndex >= data.parameters.size()) {
                    warnings.add("a parameter evaluation reads a numeric parameter that the material does not have");
                    continue;
                }
                const Vector value = numericParameter(evaluation.ParameterIndex);
                const uint32_t components = evaluation.ComponentCount != 0 ? evaluation.ComponentCount : static_cast<uint32_t>(value.size());
                write(words, boolWords, floatType + components - 1u, evaluation.BufferOffset, value, 0);
            }
        if (expressions != nullptr && expressions->UniformPreshaderData.bPreshader2) {
            warnings.add(
                "the material runs Preshader2 bytecode of the new material translator, which the translation does not read; its preshader words read as zero");
            return packBools(words, boolWords);
        }
        for (const PreshaderProgram& preshader : data.preshaders) {
            Vector value = runProgram(preshader);
            if (failure) {
                warnings.add(*failure + "; the words that program fills read as zero");
                failure.reset();
                value.clear();
            }
            if (size_t(preshader.fieldIndex) + preshader.fieldCount > data.fields.size()) {
                warnings.add("a preshader program fills fields that the material does not have");
                continue;
            }
            for (unsigned f = preshader.fieldIndex; f < preshader.fieldIndex + preshader.fieldCount; ++f) {
                const PreshaderField& field = data.fields[f];
                write(words, boolWords, static_cast<uint32_t>(field.type), field.bufferOffset, value, field.componentIndex);
            }
        }
        return packBools(words, boolWords);
    }

private:
    static constexpr uint32_t floatType = 1u;
    static constexpr uint32_t doubleType = 5u;
    static constexpr uint32_t intType = 9u;
    static constexpr uint32_t boolType = 13u;
    static constexpr uint32_t lastScalarType = 16u;
    static constexpr uint32_t wordBits = 32u;
    //! UE_LWC_RENDER_TILE_SIZE.
    static constexpr float lwcTileSize = 2097152.0f;

    using BoolWords = std::map<uint32_t, std::vector<std::pair<uint32_t, ExprId>>>;

    ExprId word(std::vector<ExprId>& words, const uint32_t index) {
        if (words.size() <= index)
            words.resize(index + 1u, graph.constant(0.0f));
        return words[index];
    }

    //! A constant integer word holds its bits, which the shader reads back with asint or asuint.
    ExprId integerWord(const int64_t bits) {
        const auto pattern = static_cast<uint32_t>(bits);
        const float value = std::bit_cast<float>(pattern);
        if (pattern != 0u && (std::isnan(value) || value == 0.0f))
            warnings.add("a preshader integer word has bits " + std::to_string(pattern) + " that a constant cannot hold; it reads as zero");
        return graph.constant(value);
    }

    //! The value types after Void are Float1-4, Double1-4, Int1-4 and Bool1-4 in every UE 5 release; UE 5.0 writes only floats and doubles.
    void write(std::vector<ExprId>& words, BoolWords& boolWords, const uint32_t type, const uint32_t offset, const Vector& value, const uint32_t first) {
        if (type < floatType || type > lastScalarType) {
            warnings.add("unsupported preshader field type " + std::to_string(type) + "; its words read as zero");
            return;
        }
        const uint32_t components = runtime::GetPreshaderValueComponents(static_cast<uint8_t>(type));
        const auto at = [&](const uint32_t k) { return value.empty() ? graph.constant(0.0f) : component(value, first + k); };
        if (type >= boolType) {
            //! UE packs bool fields as bits: the field offset counts bits, and the shader reads the word as an integer mask.
            const uint32_t index = offset / wordBits, bit = offset % wordBits;
            if (bit + components > wordBits) {
                warnings.add("a bool preshader field crosses a word; its bits read as zero");
                return;
            }
            for (uint32_t k = 0; k < components; ++k)
                boolWords[index].emplace_back(bit + k, graph.binary(ExprOp::NotEqual, at(k), graph.constant(0.0f)));
            return;
        }
        if (type >= intType) {
            for (uint32_t k = 0; k < components; ++k) {
                const ExprId truncated = graph.unary(ExprOp::Trunc, at(k));
                word(words, offset + k);
                words[offset + k] = graph.isConstant(truncated) ? integerWord(static_cast<int64_t>(graph.node(truncated).value)) : truncated;
            }
            return;
        }
        if (type >= doubleType) {
            //! A double field takes two words per component: UE 5.0 to 5.3 write the LWC tile and offset, UE 5.4 and later the high and low floats.
            for (uint32_t k = 0; k < components; ++k) {
                ExprId high = at(k), low = graph.constant(0.0f);
                if (data.game < EGame::GAME_UE5_4) {
                    high = graph.unary(ExprOp::Floor, graph.add(graph.div(at(k), graph.constant(lwcTileSize)), graph.constant(0.5f)));
                    low = graph.sub(at(k), graph.mul(high, graph.constant(lwcTileSize)));
                }
                word(words, offset + components + k);
                words[offset + k] = high;
                words[offset + components + k] = low;
            }
            return;
        }
        for (uint32_t k = 0; k < components; ++k) {
            word(words, offset + k);
            words[offset + k] = at(k);
        }
    }

    std::vector<ExprId> packBools(std::vector<ExprId>& words, const BoolWords& boolWords) {
        for (const auto& [index, bits] : boolWords) {
            word(words, index);
            const bool constant = std::ranges::all_of(bits, [&](const auto& entry) { return graph.isConstant(entry.second); });
            if (constant) {
                int64_t mask = 0;
                for (const auto& [bit, set] : bits)
                    mask |= graph.node(set).value != 0.0f ? int64_t{1} << bit : 0;
                words[index] = integerWord(mask);
                continue;
            }
            ExprId sum = graph.constant(0.0f);
            for (const auto& [bit, set] : bits)
                sum = graph.add(sum, graph.select(set, graph.constant(std::exp2(static_cast<float>(bit))), graph.constant(0.0f)));
            words[index] = sum;
        }
        return std::move(words);
    }

    Vector runProgram(const PreshaderProgram& preshader) {
        if (preshader.opcodeOffset > code.size() || preshader.opcodeSize > code.size() - preshader.opcodeOffset) {
            fail("a preshader program lies outside the preshader code");
            return {};
        }
        return run(code.subspan(preshader.opcodeOffset, preshader.opcodeSize));
    }

    void fail(std::string message) {
        if (!failure)
            failure = std::move(message);
    }

    ExprId parameter(const uint32_t index, const uint32_t component) {
        const NumericParameter& numeric = data.parameters[index];
        if (numeric.name == "SelectionColor")
            return graph.constant(numeric.value[component]);
        return graph.parameter(index, component);
    }

    uint32_t scalarCount() const {
        return static_cast<uint32_t>(std::ranges::count_if(data.parameters, [](const NumericParameter& numeric) { return !numeric.vector; }));
    }

    Vector numericParameter(const uint32_t index) {
        if (index >= data.parameters.size()) {
            fail("preshader parameter out of range");
            return {graph.constant(0.0f)};
        }
        Vector value;
        for (uint32_t c = 0; c < (data.parameters[index].vector ? 4u : 1u); ++c)
            value.push_back(parameter(index, c));
        return value;
    }

    //! EMaterialValueType: MCT_Float1 is 1, MCT_Float2 2, MCT_Float3 4, MCT_Float4 8 and MCT_Float 15.
    static uint32_t valueTypeComponents(const uint8_t type) {
        if (type >= 8)
            return 4;
        if (type >= 4)
            return 3;
        return type >= 2 ? 2 : 1;
    }

    //! UE4 values are FLinearColors, so the components past the count read as zero.
    Vector truncated(const Vector& value, const uint32_t count, const uint32_t width) {
        Vector result;
        for (uint32_t i = 0; i < width; ++i)
            result.push_back(i < count ? component(value, i) : graph.constant(0.0f));
        return result;
    }

    //! UE4 Cross coerces both operands to float3 the way CoerceParameter does, splatting an MCT_Float scalar.
    Vector crossOperand(const Vector& value, const uint8_t type) {
        if (type == 15)
            return Vector(3, component(value, 0));
        return truncated(value, std::min(valueTypeComponents(type), 3u), 3u);
    }

    Vector pop(Stack& stack) {
        if (stack.empty()) {
            fail("preshader stack underflow");
            return {graph.constant(0.0f)};
        }
        Vector value = std::move(stack.back());
        stack.pop_back();
        return value;
    }

    ExprId component(const Vector& value, const size_t index) {
        if (value.empty()) {
            fail("empty preshader value");
            return graph.constant(0.0f);
        }
        return index < value.size() ? value[index] : value.back();
    }

    template <class T>
    std::optional<T> checked(ue5parse::Result<T> value) {
        if (value)
            return std::move(*value);
        fail("malformed preshader: " + std::string(ue5parse::getErrorName(value.error().code)) + " at " + value.error().where);
        return std::nullopt;
    }

    Vector map(const Vector& a, const ExprOp op) {
        Vector r;
        for (const ExprId x : a)
            r.push_back(graph.unary(op, x));
        return r;
    }
    Vector map(const Vector& a, const Vector& b, const ExprOp op) {
        const size_t count = std::max(a.size(), b.size());
        Vector r;
        for (size_t i = 0; i < count; ++i)
            r.push_back(graph.binary(op, component(a, a.size() == 1 ? 0 : i), component(b, b.size() == 1 ? 0 : i)));
        return r;
    }
    ExprId dot(const Vector& a, const Vector& b) {
        ExprId sum = graph.constant(0.0f);
        for (size_t i = 0; i < std::min(a.size(), b.size()); ++i)
            sum = graph.add(sum, graph.mul(a[i], b[i]));
        return sum;
    }

    //! The engine divides by GetSafeDivisor, which moves a divisor below UE_DELTA in magnitude to plus or minus UE_DELTA.
    ExprId safeDivisor(const ExprId b) {
        constexpr float delta = 0.00001f;
        const ExprId signedDelta = graph.select(graph.less(b, graph.constant(0.0f)), graph.constant(-delta), graph.constant(delta));
        return graph.select(graph.less(graph.unary(ExprOp::Abs, b), graph.constant(delta)), signedDelta, b);
    }
    Vector safeDivide(const Vector& a, const Vector& b) {
        Vector divisors;
        for (const ExprId x : b)
            divisors.push_back(safeDivisor(x));
        return map(a, divisors, ExprOp::Div);
    }

    ExprId truncatedRemainder(const ExprId a, const ExprId b) { return graph.sub(a, graph.mul(b, graph.unary(ExprOp::Trunc, graph.div(a, b)))); }

    bool arithmetic(const runtime::EPreshaderOpcode opcode, Stack& stack) {
        static constexpr std::pair<runtime::EPreshaderOpcode, ExprOp> binaries[] = {
            {Add, ExprOp::Add}, {Sub, ExprOp::Sub}, {Mul, ExprOp::Mul}, {Min, ExprOp::Min}, {Max, ExprOp::Max}, {Atan2, ExprOp::Atan2},
        };
        static constexpr std::pair<runtime::EPreshaderOpcode, ExprOp> unaries[] = {
            {Sin, ExprOp::Sin},   {Cos, ExprOp::Cos},    {Tan, ExprOp::Tan},     {Asin, ExprOp::Asin}, {Acos, ExprOp::Acos},   {Atan, ExprOp::Atan},
            {Sqrt, ExprOp::Sqrt}, {Abs, ExprOp::Abs},    {Floor, ExprOp::Floor}, {Ceil, ExprOp::Ceil}, {Round, ExprOp::Round}, {Trunc, ExprOp::Trunc},
            {Sign, ExprOp::Sign}, {Frac, ExprOp::Fract}, {Exp2, ExprOp::Exp2},   {Log2, ExprOp::Log2},
        };
        if (const auto binary = std::ranges::find(binaries, opcode, &std::pair<runtime::EPreshaderOpcode, ExprOp>::first); binary != std::end(binaries)) {
            const Vector b = pop(stack), a = pop(stack);
            stack.push_back(map(a, b, binary->second));
            return true;
        }
        if (const auto unary = std::ranges::find(unaries, opcode, &std::pair<runtime::EPreshaderOpcode, ExprOp>::first); unary != std::end(unaries)) {
            stack.push_back(map(pop(stack), unary->second));
            return true;
        }
        const auto scale = [&](const Vector& a, const float factor) { return map(a, Vector{graph.constant(factor)}, ExprOp::Mul); };
        switch (opcode) {
        case Div: {
            const Vector b = pop(stack), a = pop(stack);
            stack.push_back(safeDivide(a, b));
            return true;
        }
        case Fmod:
        case Modulo: {
            const Vector b = pop(stack), a = pop(stack);
            Vector result;
            for (size_t i = 0; i < std::max(a.size(), b.size()); ++i)
                result.push_back(truncatedRemainder(component(a, a.size() == 1 ? 0 : i), component(b, b.size() == 1 ? 0 : i)));
            stack.push_back(std::move(result));
            return true;
        }
        case Clamp: {
            const Vector high = pop(stack), low = pop(stack), x = pop(stack);
            stack.push_back(map(map(x, low, ExprOp::Max), high, ExprOp::Min));
            return true;
        }
        case Saturate:
            stack.push_back(map(map(pop(stack), Vector{graph.constant(0.0f)}, ExprOp::Max), Vector{graph.constant(1.0f)}, ExprOp::Min));
            return true;
        case Fractional: {
            Vector result;
            for (const ExprId x : pop(stack))
                result.push_back(truncatedRemainder(x, graph.constant(1.0f)));
            stack.push_back(std::move(result));
            return true;
        }
        case Exp:
            stack.push_back(map(scale(pop(stack), std::numbers::log2e_v<float>), ExprOp::Exp2));
            return true;
        case Log:
            stack.push_back(scale(map(pop(stack), ExprOp::Log2), std::numbers::ln2_v<float>));
            return true;
        case Log10:
            stack.push_back(scale(map(pop(stack), ExprOp::Log2), std::numbers::ln2_v<float> / std::numbers::ln10_v<float>));
            return true;
        case Neg:
            stack.push_back(scale(pop(stack), -1.0f));
            return true;
        default:
            return false;
        }
    }

    Vector run(const std::span<const uint8_t> program) {
        Stack stack;
        const auto take = [&] { return pop(stack); };
        runtime::FPreshaderReader reader(program, data.game);
        while (!reader.IsAtEnd() && !failure) {
            const std::optional<runtime::EPreshaderOpcode> opcode = checked(reader.ReadOpcode());
            if (!opcode || arithmetic(*opcode, stack))
                continue;
            switch (*opcode) {
            case ConstantZero:
                if (const std::optional<uint32_t> count = checked(reader.ReadZeroComponents()))
                    stack.push_back(Vector(*count, graph.constant(0.0f)));
                break;
            case Constant: {
                const std::optional<runtime::FPreshaderConstant> constant = checked(reader.ReadConstant());
                if (!constant)
                    break;
                Vector value;
                for (uint8_t c = 0; c < constant->NumComponents; ++c)
                    value.push_back(graph.constant(static_cast<float>(constant->Components[c])));
                stack.push_back(std::move(value));
                break;
            }
            case Parameter:
            case ScalarParameter:
            case VectorParameter: {
                const std::optional<uint16_t> index = checked(reader.ReadParameterIndex());
                if (index)
                    stack.push_back(numericParameter(*opcode == VectorParameter ? scalarCount() + *index : *index));
                break;
            }
            case Dot: {
                const std::optional<std::optional<uint8_t>> type = checked(reader.ReadLegacyOperand());
                if (!type)
                    break;
                Vector b = take(), a = take();
                if (*type) {
                    a = truncated(a, valueTypeComponents(**type), valueTypeComponents(**type));
                    b = truncated(b, valueTypeComponents(**type), valueTypeComponents(**type));
                }
                stack.push_back({dot(a, b)});
                break;
            }
            case Cross: {
                const std::optional<std::optional<uint8_t>> type = checked(reader.ReadLegacyOperand());
                if (!type)
                    break;
                Vector b = take(), a = take();
                if (*type) {
                    a = crossOperand(a, **type);
                    b = crossOperand(b, **type);
                }
                const auto term = [&](int i, int j) {
                    return graph.sub(graph.mul(component(a, i), component(b, j)), graph.mul(component(a, j), component(b, i)));
                };
                Vector result{term(1, 2), term(2, 0), term(0, 1)};
                if (*type)
                    result.push_back(graph.constant(0.0f));
                stack.push_back(std::move(result));
                break;
            }
            case Rcp:
                stack.push_back(safeDivide(Vector{graph.constant(1.0f)}, take()));
                break;
            case Length: {
                const Vector a = take();
                stack.push_back({graph.unary(ExprOp::Sqrt, dot(a, a))});
                break;
            }
            case Normalize: {
                const Vector a = take();
                stack.push_back(map(a, Vector{graph.unary(ExprOp::Sqrt, dot(a, a))}, ExprOp::Div));
                break;
            }
            case ComponentSwizzle: {
                const std::optional<runtime::FPreshaderSwizzle> swizzle = checked(reader.ReadSwizzle());
                if (!swizzle)
                    break;
                const Vector a = take();
                Vector result;
                for (uint8_t i = 0; i < swizzle->NumComponents && i < 4; ++i)
                    result.push_back(component(a, swizzle->ComponentIndices[i]));
                stack.push_back(std::move(result));
                break;
            }
            case AppendVector: {
                const std::optional<std::optional<uint8_t>> count = checked(reader.ReadLegacyOperand());
                if (!count)
                    break;
                const Vector b = take();
                Vector a = take();
                if (*count) {
                    //! UE4 takes the first count components of the first operand and fills the rest of the FLinearColor from the second.
                    Vector result;
                    for (uint32_t i = 0; i < 4; ++i)
                        result.push_back(i < **count ? component(a, i) : component(b, i - **count));
                    stack.push_back(std::move(result));
                    break;
                }
                a.insert(a.end(), b.begin(), b.end());
                stack.push_back(std::move(a));
                break;
            }
            case TextureSize:
            case TexelSize:
                stack.push_back(textureSize(reader, *opcode == TexelSize));
                break;
            default:
                fail("unsupported preshader opcode " + std::to_string(reader.GetRawOpcode()));
            }
        }
        if (failure)
            return {};
        if (stack.size() != 1) {
            fail("preshader left an unbalanced stack");
            return {};
        }
        return stack.back();
    }

    Vector textureSize(runtime::FPreshaderReader& reader, const bool texel) {
        const std::optional<runtime::FPreshaderTextureParameter> texture = checked(reader.ReadTextureParameter());
        if (!texture)
            return {graph.constant(0.0f)};
        //! UE 4.25 keeps only the name hash, so its texture is found by index.
        const bool byIndex = data.game < EGame::GAME_UE4_26;
        if (!byIndex && texture->NameIndex >= data.preshaderNames.size()) {
            fail("preshader name out of range");
            return {graph.constant(0.0f)};
        }
        const std::string_view name = byIndex ? std::string_view("None") : data.preshaderNames[texture->NameIndex];
        const std::span sizes = data.textureSizes;
        auto found = std::ranges::find_if(sizes, [&](const TextureExtent& size) { return name != "None" && name == size.name; });
        if (found == sizes.end())
            found = std::ranges::find_if(sizes, [&](const TextureExtent& size) { return size.name.empty() && size.index == texture->TextureIndex; });
        if (found == sizes.end()) {
            fail("no texture for preshader texture size " + std::string(name));
            return {graph.constant(0.0f)};
        }
        const float extent[] = {static_cast<float>(found->width), static_cast<float>(found->height), static_cast<float>(found->depth)};
        Vector value;
        for (const float e : extent)
            value.push_back(graph.constant(!texel ? e : e > 0.0f ? 1.0f / e : 0.0f));
        return value;
    }

    ExpressionGraph& graph;
    const MaterialData& data;
    Warnings& warnings;
    std::span<const uint8_t> code;
    std::optional<std::string> failure;
};

}

std::vector<ExprId> materialUniforms(ExpressionGraph& graph, const MaterialData& data, Warnings& warnings) {
    return Preshader(graph, data, warnings).buffer();
}

}
