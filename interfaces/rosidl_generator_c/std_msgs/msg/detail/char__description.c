// generated from rosidl_generator_c/resource/idl__description.c.em
// with input from std_msgs:msg/Char.idl
// generated code does not contain a copyright notice

#include "std_msgs/msg/detail/char__functions.h"

ROSIDL_GENERATOR_C_PUBLIC_std_msgs
const rosidl_type_hash_t *
std_msgs__msg__Char__get_type_hash(
  const rosidl_message_type_support_t * type_support)
{
  (void)type_support;
  static rosidl_type_hash_t hash = {1, {
      0x3a, 0xd2, 0xd0, 0x4d, 0xd2, 0x9b, 0xa1, 0x9d,
      0x04, 0xb1, 0x66, 0x59, 0xaf, 0xa3, 0xcc, 0xae,
      0xdd, 0x69, 0x19, 0x14, 0xb0, 0x2a, 0x64, 0xe8,
      0x2e, 0x25, 0x2f, 0x2f, 0xa6, 0xa5, 0x86, 0xa9,
    }};
  return &hash;
}

#include <assert.h>
#include <string.h>

// Include directives for referenced types

// Hashes for external referenced types
#ifndef NDEBUG
#endif

static char std_msgs__msg__Char__TYPE_NAME[] = "std_msgs/msg/Char";

// Define type names, field names, and default values
static char std_msgs__msg__Char__FIELD_NAME__data[] = "data";

static rosidl_runtime_c__type_description__Field std_msgs__msg__Char__FIELDS[] = {
  {
    {std_msgs__msg__Char__FIELD_NAME__data, 4, 4},
    {
      rosidl_runtime_c__type_description__FieldType__FIELD_TYPE_UINT8,
      0,
      0,
      {NULL, 0, 0},
    },
    {NULL, 0, 0},
  },
};

const rosidl_runtime_c__type_description__TypeDescription *
std_msgs__msg__Char__get_type_description(
  const rosidl_message_type_support_t * type_support)
{
  (void)type_support;
  static bool constructed = false;
  static const rosidl_runtime_c__type_description__TypeDescription description = {
    {
      {std_msgs__msg__Char__TYPE_NAME, 17, 17},
      {std_msgs__msg__Char__FIELDS, 1, 1},
    },
    {NULL, 0, 0},
  };
  if (!constructed) {
    constructed = true;
  }
  return &description;
}

static char toplevel_type_raw_source[] =
  "// generated from rosidl_adapter/resource/msg.idl.em\n"
  "// with input from std_msgs/msg/Char.msg\n"
  "// generated code does not contain a copyright notice\n"
  "\n"
  "\n"
  "module std_msgs {\n"
  "  module msg {\n"
  "    @verbatim (language=\"comment\", text=\n"
  "      \"This was originally provided as an example message.\" \"\\\\n\"\n"
  "      \"It is deprecated as of Foxy\" \"\\\\n\"\n"
  "      \"It is recommended to create your own semantically meaningful message.\" \"\\\\n\"\n"
  "      \"However if you would like to continue using this please use the equivalent in example_msgs.\")\n"
  "    struct Char {\n"
  "      uint8 data;\n"
  "    };\n"
  "  };\n"
  "};";

static char idl_encoding[] = "idl";

// Define all individual source functions

const rosidl_runtime_c__type_description__TypeSource *
std_msgs__msg__Char__get_individual_type_description_source(
  const rosidl_message_type_support_t * type_support)
{
  (void)type_support;
  static const rosidl_runtime_c__type_description__TypeSource source = {
    {std_msgs__msg__Char__TYPE_NAME, 17, 17},
    {idl_encoding, 3, 3},
    {toplevel_type_raw_source, 565, 565},
  };
  return &source;
}

const rosidl_runtime_c__type_description__TypeSource__Sequence *
std_msgs__msg__Char__get_type_description_sources(
  const rosidl_message_type_support_t * type_support)
{
  (void)type_support;
  static rosidl_runtime_c__type_description__TypeSource sources[1];
  static const rosidl_runtime_c__type_description__TypeSource__Sequence source_sequence = {sources, 1, 1};
  static bool constructed = false;
  if (!constructed) {
    sources[0] = *std_msgs__msg__Char__get_individual_type_description_source(NULL),
    constructed = true;
  }
  return &source_sequence;
}
