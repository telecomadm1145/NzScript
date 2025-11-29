#include <iostream>
#include <vector>
#include <string>

// Mocks for dependencies
class ScriptContext;
class Variant;

namespace ir {
    class Emitter;
}

namespace AST {
    class Program;
}

int main() {
    std::cout << "Test environment setup complete." << std::endl;
    return 0;
}
