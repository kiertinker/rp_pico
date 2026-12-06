#pragma once

#include "common.h"

#include <string_view>

void getConfigsFromHttpServer(
    std::string_view page_title,
    const std::span<const std::string_view> value_descriptions,
    configurator::ConfigurationValues* config_values);