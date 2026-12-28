// typesupport.hpp — message types by name, at run time.
//
// The roc tool handles any message type this ROC ships type support for,
// without having the type compiled in: it loads the package's type support
// library by name and walks the message through introspection.

#ifndef ROC_TOOL__TYPESUPPORT_HPP_
#define ROC_TOOL__TYPESUPPORT_HPP_

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "rcpputils/shared_library.hpp"
#include "rosidl_runtime_c/message_type_support_struct.h"
#include "rosidl_runtime_cpp/message_initialization.hpp"
#include "rosidl_typesupport_introspection_cpp/message_introspection.hpp"

namespace roc
{
namespace tool
{

using rosidl_typesupport_introspection_cpp::MessageMember;
using rosidl_typesupport_introspection_cpp::MessageMembers;

// "std_msgs/msg/String" -> "std_msgs".  Throws on anything else.
std::string package_of(const std::string & type);

// Loads <package>__<typesupport>.  The interface libraries sit next to this
// program (Windows) or on its library path (Linux); nothing is looked up in
// an ament index.  Throws std::runtime_error if the library is not there.
std::shared_ptr<rcpputils::SharedLibrary> load_typesupport(
  const std::string & type, const std::string & typesupport);

// What is needed to create, fill, read and (de)serialize one message type.
struct TypeInfo
{
  std::string name;                                          // "std_msgs/msg/String"
  std::shared_ptr<rcpputils::SharedLibrary> introspection_library;
  std::shared_ptr<rcpputils::SharedLibrary> cpp_library;     // for publishers, subscriptions
  const rosidl_message_type_support_t * introspection = nullptr;
  const MessageMembers * members = nullptr;
};

// Throws std::runtime_error if this ROC has no type support for `name`.
// The result is cached; the libraries stay loaded for the life of the process.
std::shared_ptr<const TypeInfo> load_type(const std::string & name);

// One message of a type, initialised on construction and cleaned up after.
class MessageBuffer
{
public:
  explicit MessageBuffer(const MessageMembers * members)
  : members_(members), storage_(members->size_of_)
  {
    members_->init_function(storage_.data(), rosidl_runtime_cpp::MessageInitialization::ALL);
  }
  MessageBuffer(const MessageBuffer &) = delete;
  MessageBuffer & operator=(const MessageBuffer &) = delete;
  ~MessageBuffer() {members_->fini_function(storage_.data());}

  void * get() {return storage_.data();}
  const void * get() const {return storage_.data();}

private:
  const MessageMembers * members_;
  std::vector<uint8_t> storage_;   // operator new aligns for any message
};

}  // namespace tool
}  // namespace roc

#endif  // ROC_TOOL__TYPESUPPORT_HPP_
