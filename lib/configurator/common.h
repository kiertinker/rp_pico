#pragma once

#include <span>

namespace configurator {

class ConfigurationValues {
 public:
  virtual bool operator()(std::span<const char*>& values) = 0;
};

}  // namespace configurator