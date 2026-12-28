#include "fields.hpp"

#include <cmath>
#include <cstring>
#include <limits>

#include "rosidl_typesupport_introspection_cpp/field_types.hpp"

namespace roc
{
namespace tool
{

namespace
{

namespace t = rosidl_typesupport_introspection_cpp;

bool is_named(const MessageMembers * members, const char * message_namespace, const char * name)
{
  return std::strcmp(members->message_namespace_, message_namespace) == 0 &&
         std::strcmp(members->message_name_, name) == 0;
}

// Fields that take no values (see fields.hpp).
bool is_header(const MessageMembers * members) {return is_named(members, "std_msgs::msg", "Header");}
bool is_layout(const MessageMembers * members)
{
  return is_named(members, "std_msgs::msg", "MultiArrayLayout");
}

const MessageMembers * nested(const MessageMember & member)
{
  return static_cast<const MessageMembers *>(member.members_->data);
}

bool is_fixed_array(const MessageMember & member)
{
  return member.is_array_ && member.array_size_ > 0 && !member.is_upper_bound_;
}

size_t size_of(uint8_t type_id)
{
  switch (type_id) {
    case t::ROS_TYPE_BOOLEAN: return sizeof(bool);
    case t::ROS_TYPE_OCTET:
    case t::ROS_TYPE_UINT8:
    case t::ROS_TYPE_INT8:
    case t::ROS_TYPE_CHAR: return 1;
    case t::ROS_TYPE_WCHAR:
    case t::ROS_TYPE_UINT16:
    case t::ROS_TYPE_INT16: return 2;
    case t::ROS_TYPE_UINT32:
    case t::ROS_TYPE_INT32:
    case t::ROS_TYPE_FLOAT: return 4;
    case t::ROS_TYPE_UINT64:
    case t::ROS_TYPE_INT64:
    case t::ROS_TYPE_DOUBLE: return 8;
    case t::ROS_TYPE_LONG_DOUBLE: return sizeof(long double);
    default: return 0;
  }
}

// ── UTF-8 <-> UTF-16, for wstring fields ──────────────────────────────────

std::u16string to_utf16(const std::string & text)
{
  std::u16string out;
  size_t i = 0;
  while (i < text.size()) {
    const unsigned char lead = static_cast<unsigned char>(text[i]);
    uint32_t code = 0xfffd;       // what a broken sequence becomes
    size_t length = 1;
    if (lead < 0x80) {
      code = lead;
    } else if ((lead & 0xe0) == 0xc0) {
      length = 2;
    } else if ((lead & 0xf0) == 0xe0) {
      length = 3;
    } else if ((lead & 0xf8) == 0xf0) {
      length = 4;
    }
    if (length > 1) {
      if (i + length <= text.size()) {
        uint32_t value = lead & (0xffu >> (length + 1));
        bool valid = true;
        for (size_t k = 1; k < length; ++k) {
          const unsigned char next = static_cast<unsigned char>(text[i + k]);
          valid = valid && (next & 0xc0) == 0x80;
          value = (value << 6) | (next & 0x3fu);
        }
        if (valid && value <= 0x10ffff && !(value >= 0xd800 && value <= 0xdfff)) {
          code = value;
        } else {
          length = 1;
        }
      } else {
        length = 1;
      }
    }
    if (code >= 0x10000) {
      code -= 0x10000;
      out.push_back(static_cast<char16_t>(0xd800 + (code >> 10)));
      out.push_back(static_cast<char16_t>(0xdc00 + (code & 0x3ff)));
    } else {
      out.push_back(static_cast<char16_t>(code));
    }
    i += length;
  }
  return out;
}

std::string to_utf8(const std::u16string & text)
{
  std::string out;
  for (size_t i = 0; i < text.size(); ++i) {
    uint32_t code = text[i];
    if (code >= 0xd800 && code <= 0xdbff && i + 1 < text.size() &&
      text[i + 1] >= 0xdc00 && text[i + 1] <= 0xdfff)
    {
      code = 0x10000 + ((code - 0xd800) << 10) + (text[i + 1] - 0xdc00);
      ++i;
    } else if (code >= 0xd800 && code <= 0xdfff) {
      code = 0xfffd;              // a lone surrogate
    }
    if (code < 0x80) {
      out.push_back(static_cast<char>(code));
    } else if (code < 0x800) {
      out.push_back(static_cast<char>(0xc0 | (code >> 6)));
      out.push_back(static_cast<char>(0x80 | (code & 0x3f)));
    } else if (code < 0x10000) {
      out.push_back(static_cast<char>(0xe0 | (code >> 12)));
      out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3f)));
      out.push_back(static_cast<char>(0x80 | (code & 0x3f)));
    } else {
      out.push_back(static_cast<char>(0xf0 | (code >> 18)));
      out.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3f)));
      out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3f)));
      out.push_back(static_cast<char>(0x80 | (code & 0x3f)));
    }
  }
  return out;
}

// ── a value converted to the C++ type of a field ──────────────────────────

struct Converted
{
  alignas(16) unsigned char raw[16] = {0};    // any number, bool or character
  std::string text;
  std::u16string wide_text;

  const void * pointer(uint8_t type_id) const
  {
    if (type_id == t::ROS_TYPE_STRING) {return &text;}
    if (type_id == t::ROS_TYPE_WSTRING) {return &wide_text;}
    return raw;
  }
};

// The nearest whole number within [low, high].
template<typename T>
void store_integer(const osc::Argument & value, Converted & out)
{
  const T low = (std::numeric_limits<T>::lowest)();
  const T high = (std::numeric_limits<T>::max)();
  T result = 0;
  if (value.type == osc::Argument::Type::Int) {
    if (std::numeric_limits<T>::is_signed) {
      const int64_t limited =
        value.i < static_cast<int64_t>(low) ? static_cast<int64_t>(low) :
        value.i > static_cast<int64_t>(high) ? static_cast<int64_t>(high) : value.i;
      result = static_cast<T>(limited);
    } else {
      const uint64_t positive = value.i < 0 ? 0 : static_cast<uint64_t>(value.i);
      result = static_cast<T>(positive > static_cast<uint64_t>(high) ? high : positive);
    }
  } else {
    const long double rounded = std::nearbyint(static_cast<long double>(value.f));
    if (rounded <= static_cast<long double>(low)) {
      result = low;
    } else if (rounded >= static_cast<long double>(high)) {
      result = high;
    } else {
      result = static_cast<T>(rounded);
    }
  }
  std::memcpy(out.raw, &result, sizeof(result));
}

template<typename T>
void store_real(const osc::Argument & value, Converted & out)
{
  const T result = static_cast<T>(value.number());
  std::memcpy(out.raw, &result, sizeof(result));
}

// Empty string on success.
std::string convert(uint8_t type_id, const osc::Argument & value, Converted & out)
{
  const bool text_field = type_id == t::ROS_TYPE_STRING || type_id == t::ROS_TYPE_WSTRING;
  if (text_field != (value.type == osc::Argument::Type::String)) {
    return text_field ? "a number where a text is expected" : "a text where a number is expected";
  }
  if (value.type == osc::Argument::Type::Float && !std::isfinite(value.f) &&
    type_id != t::ROS_TYPE_FLOAT && type_id != t::ROS_TYPE_DOUBLE &&
    type_id != t::ROS_TYPE_LONG_DOUBLE)
  {
    return "not a finite number";
  }
  switch (type_id) {
    case t::ROS_TYPE_STRING: out.text = value.s; break;
    case t::ROS_TYPE_WSTRING: out.wide_text = to_utf16(value.s); break;
    case t::ROS_TYPE_BOOLEAN: {
        const bool result = value.number() != 0.0;
        std::memcpy(out.raw, &result, sizeof(result));
        break;
      }
    case t::ROS_TYPE_FLOAT: store_real<float>(value, out); break;
    case t::ROS_TYPE_DOUBLE: store_real<double>(value, out); break;
    case t::ROS_TYPE_LONG_DOUBLE: store_real<long double>(value, out); break;
    case t::ROS_TYPE_OCTET:
    case t::ROS_TYPE_UINT8:
    case t::ROS_TYPE_CHAR: store_integer<uint8_t>(value, out); break;
    case t::ROS_TYPE_INT8: store_integer<int8_t>(value, out); break;
    case t::ROS_TYPE_WCHAR:
    case t::ROS_TYPE_UINT16: store_integer<uint16_t>(value, out); break;
    case t::ROS_TYPE_INT16: store_integer<int16_t>(value, out); break;
    case t::ROS_TYPE_UINT32: store_integer<uint32_t>(value, out); break;
    case t::ROS_TYPE_INT32: store_integer<int32_t>(value, out); break;
    case t::ROS_TYPE_UINT64: store_integer<uint64_t>(value, out); break;
    case t::ROS_TYPE_INT64: store_integer<int64_t>(value, out); break;
    default: return "a field type this tool does not know";
  }
  return "";
}

void assign_scalar(uint8_t type_id, void * field, const Converted & value)
{
  if (type_id == t::ROS_TYPE_STRING) {
    *static_cast<std::string *>(field) = value.text;
  } else if (type_id == t::ROS_TYPE_WSTRING) {
    *static_cast<std::u16string *>(field) = value.wide_text;
  } else {
    std::memcpy(field, value.raw, size_of(type_id));
  }
}

// The value of a number, bool or character field held at `raw`.
osc::Argument to_argument(uint8_t type_id, const void * raw, bool wide_floats)
{
  switch (type_id) {
    case t::ROS_TYPE_BOOLEAN: return osc::Argument::integer(*static_cast<const bool *>(raw) ? 1 : 0);
    case t::ROS_TYPE_OCTET:
    case t::ROS_TYPE_UINT8:
    case t::ROS_TYPE_CHAR: return osc::Argument::integer(*static_cast<const uint8_t *>(raw));
    case t::ROS_TYPE_INT8: return osc::Argument::integer(*static_cast<const int8_t *>(raw));
    case t::ROS_TYPE_WCHAR:
    case t::ROS_TYPE_UINT16: return osc::Argument::integer(*static_cast<const uint16_t *>(raw));
    case t::ROS_TYPE_INT16: return osc::Argument::integer(*static_cast<const int16_t *>(raw));
    case t::ROS_TYPE_UINT32: return osc::Argument::integer(*static_cast<const uint32_t *>(raw));
    case t::ROS_TYPE_INT32: return osc::Argument::integer(*static_cast<const int32_t *>(raw));
    case t::ROS_TYPE_INT64: return osc::Argument::integer(*static_cast<const int64_t *>(raw));
    case t::ROS_TYPE_UINT64: {
        const uint64_t value = *static_cast<const uint64_t *>(raw);
        const uint64_t limit = static_cast<uint64_t>((std::numeric_limits<int64_t>::max)());
        return osc::Argument::integer(static_cast<int64_t>(value > limit ? limit : value));
      }
    case t::ROS_TYPE_FLOAT: return osc::Argument::real(*static_cast<const float *>(raw));
    case t::ROS_TYPE_DOUBLE: return osc::Argument::real(*static_cast<const double *>(raw), wide_floats);
    case t::ROS_TYPE_LONG_DOUBLE:
      return osc::Argument::real(
        static_cast<double>(*static_cast<const long double *>(raw)), wide_floats);
    default: return osc::Argument::integer(0);
  }
}

// ── filling ───────────────────────────────────────────────────────────────

struct Filler
{
  const std::vector<osc::Argument> & values;
  const Stamp & stamp;
  size_t next = 0;
  std::string error;

  size_t left() const {return values.size() - next;}

  void stamp_header(const MessageMembers * header, void * message)
  {
    for (uint32_t i = 0; i < header->member_count_; ++i) {
      const MessageMember & member = header->members_[i];
      if (std::strcmp(member.name_, "stamp") != 0 || member.type_id_ != t::ROS_TYPE_MESSAGE) {
        continue;
      }
      const MessageMembers * time = nested(member);
      void * field = static_cast<uint8_t *>(message) + member.offset_;
      for (uint32_t k = 0; k < time->member_count_; ++k) {
        const MessageMember & part = time->members_[k];
        void * target = static_cast<uint8_t *>(field) + part.offset_;
        if (std::strcmp(part.name_, "sec") == 0 && part.type_id_ == t::ROS_TYPE_INT32) {
          std::memcpy(target, &stamp.sec, sizeof(stamp.sec));
        } else if (std::strcmp(part.name_, "nanosec") == 0 && part.type_id_ == t::ROS_TYPE_UINT32) {
          std::memcpy(target, &stamp.nanosec, sizeof(stamp.nanosec));
        }
      }
    }
  }

  bool fail(const MessageMember & member, const std::string & reason)
  {
    error = std::string("field '") + member.name_ + "': " + reason;
    return false;
  }

  bool message(const MessageMembers * members, void * target)
  {
    for (uint32_t i = 0; i < members->member_count_; ++i) {
      const MessageMember & member = members->members_[i];
      void * field = static_cast<uint8_t *>(target) + member.offset_;

      if (member.type_id_ == t::ROS_TYPE_MESSAGE) {
        const MessageMembers * sub = nested(member);
        if (!member.is_array_) {
          if (is_header(sub)) {
            stamp_header(sub, field);
          } else if (!is_layout(sub)) {
            if (!message(sub, field)) {return false;}
          }
        } else if (is_fixed_array(member) && member.get_function != nullptr) {
          for (size_t k = 0; k < member.array_size_; ++k) {
            if (!message(sub, member.get_function(field, k))) {return false;}
          }
        }
        // A sequence of messages stays empty.
        continue;
      }

      Converted converted;
      if (!member.is_array_) {
        if (left() == 0) {
          continue;
        }
        const std::string reason = convert(member.type_id_, values[next], converted);
        if (!reason.empty()) {return fail(member, reason);}
        assign_scalar(member.type_id_, field, converted);
        ++next;
        continue;
      }

      if (member.assign_function == nullptr) {
        return fail(member, "an array this tool cannot write");
      }
      size_t count = left();
      if (is_fixed_array(member)) {
        count = count < member.array_size_ ? count : member.array_size_;
      } else {
        if (member.is_upper_bound_ && count > member.array_size_) {
          return fail(
            member, "takes at most " + std::to_string(member.array_size_) + " values, " +
            std::to_string(count) + " given");
        }
        if (member.resize_function == nullptr) {
          return fail(member, "a sequence this tool cannot resize");
        }
        member.resize_function(field, count);
      }
      for (size_t k = 0; k < count; ++k) {
        const std::string reason = convert(member.type_id_, values[next], converted);
        if (!reason.empty()) {return fail(member, reason);}
        member.assign_function(field, k, converted.pointer(member.type_id_));
        ++next;
      }
    }
    return true;
  }
};

// ── reading ───────────────────────────────────────────────────────────────

struct Reader
{
  std::vector<osc::Argument> & values;
  size_t limit;
  bool wide_floats;

  bool push(osc::Argument value)
  {
    if (values.size() >= limit) {
      return false;
    }
    values.push_back(std::move(value));
    return true;
  }

  bool value(uint8_t type_id, const void * raw)
  {
    if (type_id == t::ROS_TYPE_STRING) {
      return push(osc::Argument::text(*static_cast<const std::string *>(raw)));
    }
    if (type_id == t::ROS_TYPE_WSTRING) {
      return push(osc::Argument::text(to_utf8(*static_cast<const std::u16string *>(raw))));
    }
    return push(to_argument(type_id, raw, wide_floats));
  }

  bool message(const MessageMembers * members, const void * source)
  {
    for (uint32_t i = 0; i < members->member_count_; ++i) {
      const MessageMember & member = members->members_[i];
      const void * field = static_cast<const uint8_t *>(source) + member.offset_;

      if (member.type_id_ == t::ROS_TYPE_MESSAGE) {
        const MessageMembers * sub = nested(member);
        if (!member.is_array_) {
          if (!is_header(sub) && !is_layout(sub)) {
            if (!message(sub, field)) {return false;}
          }
        } else if (member.size_function != nullptr && member.get_const_function != nullptr) {
          const size_t count = member.size_function(field);
          for (size_t k = 0; k < count; ++k) {
            if (!message(sub, member.get_const_function(field, k))) {return false;}
          }
        }
        continue;
      }

      if (!member.is_array_) {
        if (!value(member.type_id_, field)) {return false;}
        continue;
      }
      if (member.size_function == nullptr) {
        continue;
      }
      const size_t count = member.size_function(field);
      const bool text =
        member.type_id_ == t::ROS_TYPE_STRING || member.type_id_ == t::ROS_TYPE_WSTRING;
      for (size_t k = 0; k < count; ++k) {
        if (text) {
          if (member.get_const_function == nullptr) {break;}
          if (!value(member.type_id_, member.get_const_function(field, k))) {return false;}
        } else {
          // fetch copies the element out, which also works for std::vector<bool>.
          if (member.fetch_function == nullptr) {break;}
          alignas(16) unsigned char element[16] = {0};
          member.fetch_function(field, k, element);
          if (!value(member.type_id_, element)) {return false;}
        }
      }
    }
    return true;
  }
};

}  // namespace

std::string fill_fields(
  const MessageMembers * members, void * message,
  const std::vector<osc::Argument> & values, const Stamp & stamp)
{
  Filler filler{values, stamp, 0, ""};
  if (!filler.message(members, message)) {
    return filler.error;
  }
  if (filler.left() > 0) {
    return std::to_string(values.size()) + " values given, the type takes " +
           std::to_string(filler.next);
  }
  return "";
}

bool read_fields(
  const MessageMembers * members, const void * message,
  std::vector<osc::Argument> & values, size_t limit, bool wide_floats)
{
  Reader reader{values, limit, wide_floats};
  return reader.message(members, message);
}

}  // namespace tool
}  // namespace roc
