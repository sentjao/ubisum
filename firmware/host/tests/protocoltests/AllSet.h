#pragma once
#include <pb.h>
#include <pb_common.h>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// The "all set" check of the writers' tests: in protobuf an unset field and
// a forgotten one look the same, so a message written with every value known
// must hold every field. A field is named by its path of tags from the
// message checked, e.g. "8.1.8.5".
namespace ubisum::tests {

inline std::string tagPath(std::initializer_list<pb_size_t> tags)
{
    std::string path;
    for (pb_size_t tag : tags)
    {
        if (!path.empty())
            path += '.';
        path += std::to_string(tag);
    }
    return path;
}

// Every field left unset, nested messages included: an optional field
// without its value, an empty list. Of a oneof only the branch set is
// walked. A callback field is not seen. A repeated message is walked in
// each of its elements.
inline void collectUnset(const pb_msgdesc_t* message, const void* data, const std::string& prefix,
                         std::vector<std::string>& unset)
{
    pb_field_iter_t field;
    if (!pb_field_iter_begin_const(&field, message, data))
        return;
    do
    {
        if (PB_ATYPE(field.type) != PB_ATYPE_STATIC)
            continue;
        const std::string path = prefix.empty() ? std::to_string(field.tag) : prefix + "." + std::to_string(field.tag);
        size_t count = 1;
        switch (PB_HTYPE(field.type)) {
            case PB_HTYPE_OPTIONAL:
                if (field.pSize != nullptr && !*static_cast<const bool*>(field.pSize))
                {
                    unset.push_back(path);
                    continue;
                }
                break;
            case PB_HTYPE_REPEATED:
                count = *static_cast<const pb_size_t*>(field.pSize);
                if (count == 0)
                {
                    unset.push_back(path);
                    continue;
                }
                break;
            case PB_HTYPE_ONEOF:
                if (*static_cast<const pb_size_t*>(field.pSize) != field.tag)
                    continue;
                break;
            default:
                break;
        }
        if (!PB_LTYPE_IS_SUBMSG(field.type))
            continue;
        for (size_t index = 0; index < count; ++index)
        {
            const void* element = static_cast<const uint8_t*>(field.pData) + index * field.data_size;
            collectUnset(field.submsg_desc, element, path, unset);
        }
    } while (pb_field_iter_next(&field));
}

inline std::vector<std::string> unsetFields(const pb_msgdesc_t* message, const void* data)
{
    std::vector<std::string> unset;
    collectUnset(message, data, "", unset);
    return unset;
}

} // namespace ubisum::tests
