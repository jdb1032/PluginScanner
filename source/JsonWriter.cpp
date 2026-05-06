#include "JsonWriter.h"

#include <sstream>
#include <iomanip>

//==============================================================================
// Helpers
//==============================================================================

static std::string indent(int level)
{
    return std::string(static_cast<size_t>(level) * 2u, ' ');
}

//==============================================================================
std::string JsonWriter::writePluginList(const std::vector<PluginInfo>& plugins, bool pretty)
{
    std::ostringstream out;

    if (pretty)
    {
        out << "[\n";
        for (size_t i = 0; i < plugins.size(); ++i)
        {
            out << writePlugin(plugins[i], pretty);
            if (i + 1 < plugins.size())
                out << ",";
            out << "\n";
        }
        out << "]\n";
    }
    else
    {
        out << "[";
        for (size_t i = 0; i < plugins.size(); ++i)
        {
            out << writePlugin(plugins[i], pretty);
            if (i + 1 < plugins.size())
                out << ",";
        }
        out << "]";
    }

    return out.str();
}

//==============================================================================
std::string JsonWriter::writePlugin(const PluginInfo& info, bool pretty)
{
    std::ostringstream out;
    const int base = pretty ? 1 : 0;  // object body indent level

    auto field = [&](const std::string& key, const std::string& value, bool comma)
    {
        if (value.empty())
            return;
        out << jsonField(key, value, pretty, base, comma);
    };

    if (pretty)
        out << indent(base - 1) << "  {\n";   // 2-space indent for opening brace
    else
        out << "{";

    // ── Required fields ──────────────────────────────────────────────────────
    // Always emitted; we use placeholder strings for required fields that were
    // missing rather than omitting them, so consumers never get a partial object.

    auto requiredField = [&](const std::string& key, const std::string& value, bool comma)
    {
        out << jsonField(key, value.empty() ? "(unknown)" : value, pretty, base, comma);
    };

    // Check which optional fields exist to determine trailing commas correctly
    const bool hasVersion         = !info.version.empty();
    const bool hasUid             = !info.uid.empty();
    const bool hasCategory        = !info.category.empty();
    const bool hasDescriptiveName = !info.descriptiveName.empty();

    // Count optional fields that follow the last required field
    int optionalCount = (hasVersion ? 1 : 0)
                      + (hasUid     ? 1 : 0)
                      + (hasCategory ? 1 : 0)
                      + (hasDescriptiveName ? 1 : 0);

    requiredField("name",   info.name,   true);
    requiredField("vendor", info.vendor, true);
    requiredField("format", info.format, true);
    requiredField("path",   info.path,   optionalCount > 0);

    // ── Optional fields ──────────────────────────────────────────────────────

    if (hasVersion)
    {
        --optionalCount;
        field("version", info.version, optionalCount > 0);
    }
    if (hasUid)
    {
        --optionalCount;
        field("uid", info.uid, optionalCount > 0);
    }
    if (hasCategory)
    {
        --optionalCount;
        field("category", info.category, optionalCount > 0);
    }
    if (hasDescriptiveName)
    {
        --optionalCount;
        field("descriptiveName", info.descriptiveName, optionalCount > 0);
    }

    if (pretty)
        out << indent(base - 1) << "  }";
    else
        out << "}";

    return out.str();
}

//==============================================================================
std::string JsonWriter::jsonField(const std::string& key,
                                  const std::string& value,
                                  bool   pretty,
                                  int    indentLevel,
                                  bool   trailingComma)
{
    std::ostringstream out;

    if (pretty)
        out << indent(indentLevel);

    out << '"' << jsonEscape(key) << '"';
    out << (pretty ? ": " : ":");
    out << '"' << jsonEscape(value) << '"';

    if (trailingComma)
        out << ",";

    if (pretty)
        out << "\n";

    return out.str();
}

//==============================================================================
std::string JsonWriter::jsonEscape(const std::string& s)
{
    std::ostringstream out;

    for (unsigned char c : s)
    {
        switch (c)
        {
            case '"':  out << "\\\""; break;
            case '\\': out << "\\\\"; break;
            case '\b': out << "\\b";  break;
            case '\f': out << "\\f";  break;
            case '\n': out << "\\n";  break;
            case '\r': out << "\\r";  break;
            case '\t': out << "\\t";  break;
            default:
                if (c < 0x20)
                {
                    // Control character → \uXXXX escape
                    out << "\\u"
                        << std::hex << std::setw(4) << std::setfill('0')
                        << static_cast<int>(c);
                }
                else
                {
                    out << static_cast<char>(c);
                }
                break;
        }
    }

    return out.str();
}

//==============================================================================
std::string JsonWriter::writeSinglePlugin(const PluginInfo& info, bool pretty, int /*indentLevel*/)
{
    return writePlugin(info, pretty);
}
