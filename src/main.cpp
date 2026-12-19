#include <stdio.h>
#include <cstdlib>
import ini;
import std;

int main(int argc, char* argv[]) {
  ini::config config;
  if (argc > 1 && !config.load(argv[1])) {
    if (argc > 2) {
      if (const auto ec = config.save(argv[2])) {
        std::println(stderr, "Error: {}", ec.message());
        return EXIT_FAILURE;
      }
    } else {
      config.save(std::cout, { .comments = true });
    }
    return EXIT_SUCCESS;
  }
  return EXIT_FAILURE;
}
