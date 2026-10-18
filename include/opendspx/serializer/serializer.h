#ifndef OPENDSPX_SERIALIZER_SERIALIZER_H
#define OPENDSPX_SERIALIZER_SERIALIZER_H

#include <iosfwd>

#include <stdcorelib/flags.h>

#include <opendspx/model.h>

#include <opendspx/serializer/opendspxserializerglobal.h>
#include <opendspx/serializer/serializationerror.h>

namespace opendspx {

    class OPENDSPX_SERIALIZER_EXPORT Serializer {
    public:
        enum ConversionOptionFlag {
            FailFast = 0x0001,
            CheckError = 0x0002,
            TolerateRedundantProperty = 0x0004,
            CheckWarning = 0x0008,
        };
        STDC_DECLARE_FLAGS(ConversionOption, ConversionOptionFlag)

        enum OutputOptionFlag {
            Compress = 0x0001,
            WriteSchema = 0x0002,
        };
        STDC_DECLARE_FLAGS(OutputOption, OutputOptionFlag)

        static std::string versionToText(Model::Version version);
        static Model::Version versionFromText(const std::string &text, bool *ok = nullptr);

        static void serialize(std::ostream &out, const Model &model, SerializationErrorList &errors, ConversionOption conversionOptions = {ConversionOption(FailFast) | ConversionOption(CheckError)}, OutputOption outputOptions = {WriteSchema});
        static Model deserialize(std::istream &in, SerializationErrorList &errors, ConversionOption conversionOptions = {ConversionOption(FailFast) | ConversionOption(CheckError)});
    };

    STDC_DECLARE_OPERATORS_FOR_FLAGS(Serializer::ConversionOption)
    STDC_DECLARE_OPERATORS_FOR_FLAGS(Serializer::OutputOption)

}

#endif //OPENDSPX_SERIALIZER_SERIALIZER_H
