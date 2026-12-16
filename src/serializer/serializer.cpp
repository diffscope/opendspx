#include "serializer.h"

#include "zstdstreambuf_p.h"

#include <array>
#include <cassert>
#include <ios>
#include <iterator>
#include <memory>
#include <string>

#include <stdcorelib/support/json.h>

#include <opendspx/model.h>

#include <opendspx/serializer/jsonconverterv1.h>
#include <opendspx/serializer/serializationerror.h>

namespace opendspx {

    namespace {

        bool isZstdHeader(std::istream &in) {
            using traits_type = std::streambuf::traits_type;

            auto *buf = in.rdbuf();
            std::array<unsigned char, 4> header{};

            const auto first = buf->sgetc();
            if (traits_type::eq_int_type(first, traits_type::eof())) {
                return false;
            }
            header[0] = static_cast<unsigned char>(traits_type::to_char_type(first));

            int count = 1;
            while (count < 4) {
                const auto ch = buf->snextc();
                if (traits_type::eq_int_type(ch, traits_type::eof())) {
                    break;
                }
                header[count] = static_cast<unsigned char>(traits_type::to_char_type(ch));
                ++count;
            }

            for (int i = 1; i < count; ++i) {
                if (buf->sungetc() == traits_type::eof()) {
                    return false;
                }
            }

            if (count < 4) {
                return false;
            }
            return header[0] == 0x28 && header[1] == 0xB5 && header[2] == 0x2F && header[3] == 0xFD;
        }

    }

    std::string Serializer::versionToText(Model::Version version) {
        switch (version) {
            case Model::Version::V1:
                return "1.0.0";
            default:
                return {};
        }
    }

    Model::Version Serializer::versionFromText(const std::string &text, bool *ok) {
        if (ok)
            *ok = true;
        if (text == "1.0.0") {
            return Model::Version::V1;
        }
        if (ok)
            *ok = false;
        return {};
    }

    void Serializer::serialize(std::ostream &out, const Model &model, SerializationErrorList &errors, ConversionOption conversionOptions, OutputOption outputOptions) {
        stdc::json::Value doc;
        switch (model.version) {
            case Model::Version::V1:
                doc = JsonConverterV1::toJson(model, errors, conversionOptions);
                if (outputOptions & WriteSchema) {
                    (*doc.asObject())["$schema"] = JsonConverterV1::schemaUrl();
                }
                break;
            default: {
                errors.addError<UnrecognizedVersionError>(static_cast<int>(model.version));
                return;
            }
        }

        std::ostream *jsonOutput = &out;
        std::unique_ptr<ZstdStreamBuf> zstdBuf;
        std::unique_ptr<std::ostream> zstdOut;

        if (outputOptions & Compress) {
            zstdBuf = std::make_unique<ZstdStreamBuf>(out);
            if (!zstdBuf->good()) {
                errors.addError<CompressionFailureError>(zstdBuf->errorMessage());
                return;
            }

            zstdOut = std::make_unique<std::ostream>(zstdBuf.get());
            jsonOutput = zstdOut.get();
        }

        // Text that is not valid UTF-8 comes back with the offending bytes replaced, rather than
        // failing the write outright
        const auto text = doc.toJson();
        jsonOutput->write(text.data(), static_cast<std::streamsize>(text.size()));

        if (outputOptions & Compress) {
            zstdOut->flush();

            if (!zstdBuf->finish()) {
                errors.addError<CompressionFailureError>(zstdBuf->errorMessage());
            }
        }
    }

    Model Serializer::deserialize(std::istream &in, SerializationErrorList &errors, ConversionOption conversionOptions) {
        std::istream *jsonInput = &in;
        std::unique_ptr<ZstdStreamBuf> zstdBuf;
        std::unique_ptr<std::istream> zstdIn;

        if (isZstdHeader(in)) {
            zstdBuf = std::make_unique<ZstdStreamBuf>(in);
            if (!zstdBuf->good()) {
                errors.addError<CompressionFailureError>(zstdBuf->errorMessage());
                return {};
            }
            zstdIn = std::make_unique<std::istream>(zstdBuf.get());
            jsonInput = zstdIn.get();
        }

        std::string text;
        {
            std::array<char, 1 << 16> buffer;
            auto *input = jsonInput->rdbuf();
            while (true) {
                const auto n = input->sgetn(buffer.data(), static_cast<std::streamsize>(buffer.size()));
                if (n <= 0) {
                    break;
                }
                text.append(buffer.data(), static_cast<size_t>(n));
                if (n < static_cast<std::streamsize>(buffer.size())) {
                    break;
                }
            }
        }
        if (zstdBuf && zstdBuf->hasError()) {
            errors.addError<CompressionFailureError>(zstdBuf->errorMessage());
            return {};
        }

        stdc::json::ParseError parseError;
        auto doc = stdc::json::Value::fromJson(text, false, &parseError);
        if (parseError) {
            errors.addError<JsonParseFailureError>(std::move(parseError));
            return {};
        }
        if (!doc.isObject()) {
            errors.addError<JsonRootIsNotObjectError>();
        }
        if (auto *object = doc.asObject()) {
            object->erase("$schema");
        }
        const auto &versionValue = doc["version"];
        if (!versionValue.isString()) {
            errors.addError<UnrecognizedVersionError>(std::string{});
            return {};
        }
        const auto &versionText = versionValue.toString();
        bool ok;
        auto version = versionFromText(versionText, &ok);
        if (!ok) {
            errors.addError<UnrecognizedVersionError>(versionText);
            return {};
        }
        switch (version) {
            case Model::Version::V1:
                return JsonConverterV1::fromJson<Model>(doc, errors, conversionOptions);
        }
        assert(false && "Unrecognized version");
        return {};
    }

}
