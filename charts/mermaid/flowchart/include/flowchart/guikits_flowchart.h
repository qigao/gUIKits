#pragma once

namespace gUIkits {
class Box;
class Element;
}

namespace mermaid::flowchart {

struct LayoutSnapshot;

// Build a detached, Box-owned preview from a measured flowchart layout.
gUIkits::Element* create_guikits_flowchart(gUIkits::Box& box, const LayoutSnapshot& layout);

} // namespace mermaid::flowchart
