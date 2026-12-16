#include "markdown_demo_application.hpp"

int main(int, char** argv) {
    try {
        with_application(argv[0], true, [](auto& host, auto&, auto&, auto&) {
            if (const auto run = host.run(); !run)
                throw std::runtime_error(run.error.message);
        });
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Markdown demo: " << error.what() << '\n';
        return 1;
    }
}
