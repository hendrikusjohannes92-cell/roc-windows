#include "typesupport.hpp"

#include <map>
#include <mutex>
#include <stdexcept>

#include "rclcpp/typesupport_helpers.hpp"

namespace roc
{
namespace tool
{

std::string package_of(const std::string & type)
{
  const size_t slash = type.find('/');
  if (slash == std::string::npos || slash == 0 || type.find("/msg/") == std::string::npos) {
    throw std::runtime_error("'" + type + "' is not a message type like std_msgs/msg/String");
  }
  return type.substr(0, slash);
}

std::shared_ptr<rcpputils::SharedLibrary> load_typesupport(
  const std::string & type, const std::string & typesupport)
{
  const std::string name = package_of(type) + "__" + typesupport;
  try {
    return std::make_shared<rcpputils::SharedLibrary>(rcpputils::get_platform_library_name(name));
  } catch (const std::exception &) {
    throw std::runtime_error(
            "no type support for " + type + " in this ROC (" +
            rcpputils::get_platform_library_name(name) + " not found)");
  }
}

std::shared_ptr<const TypeInfo> load_type(const std::string & name)
{
  static std::mutex mutex;
  static std::map<std::string, std::shared_ptr<const TypeInfo>> cache;
  std::lock_guard<std::mutex> lock(mutex);
  const auto found = cache.find(name);
  if (found != cache.end()) {
    return found->second;
  }
  auto info = std::make_shared<TypeInfo>();
  info->name = name;
  info->introspection_library = load_typesupport(name, "rosidl_typesupport_introspection_cpp");
  info->cpp_library = load_typesupport(name, "rosidl_typesupport_cpp");
  try {
    info->introspection = rclcpp::get_message_typesupport_handle(
      name, "rosidl_typesupport_introspection_cpp", *info->introspection_library);
    // Fails here, and not later in a publisher, if the package has no such message.
    rclcpp::get_message_typesupport_handle(name, "rosidl_typesupport_cpp", *info->cpp_library);
  } catch (const std::exception &) {
    throw std::runtime_error("no message " + name + " in this ROC");
  }
  info->members = static_cast<const MessageMembers *>(info->introspection->data);
  cache[name] = info;
  return info;
}

}  // namespace tool
}  // namespace roc
