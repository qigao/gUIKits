#include <gUIkits/application/application.h>
#include <tinytest.hpp>

spec("C++ application without Toad or standard components") {
  it("uses only structural tags by default and rejects unavailable widgets") {
    using namespace gUIkits;
    DesktopApplicationBuilder plain(nullptr);
    auto built = plain.xml_entry(R"(<ui name="Basic"><main><p>Ready</p></main></ui>)").build();
    check(static_cast<bool>(built));
    DesktopApplicationBuilder missing(nullptr);
    auto rejected = missing.xml_entry(R"(<ui name="Missing"><button>Save</button></ui>)").build();
    check(!rejected);
  }
}
