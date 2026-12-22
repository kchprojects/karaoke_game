#include "karaoke/core/version.hpp"

#include <iostream>

int main() {
    std::cout << "analysis_cli " << karaoke::core::version << '\n';
    return 0;
}