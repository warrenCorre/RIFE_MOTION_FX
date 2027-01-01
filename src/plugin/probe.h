#pragma once

// Phase 1b host probe: records what Resolve gives the plugin. Temporary; removed once the questions in
// docs/DEVELOPMENT_PLAN.md are answered.

#include "ofxCore.h"

#include <sstream>
#include <string>

namespace rmfx::probe {

// One log line of key=value pairs, written when the object is destroyed.
class Line {
public:
    explicit Line(const char* event);
    ~Line();
    Line(const Line&) = delete;
    Line& operator=(const Line&) = delete;

    template <class T>
    Line& add(const char* key, const T& value) {
        text_ << ' ' << key << '=' << value;
        return *this;
    }

private:
    std::ostringstream text_;
};

// Property values as text, comma separated; "none" when the host does not supply the property.
std::string intProp(OfxPropertySetHandle props, const char* name);
std::string doubleProp(OfxPropertySetHandle props, const char* name);
std::string stringProp(OfxPropertySetHandle props, const char* name);

// Wraps the plugin's entry point to record each action and its raw arguments.
OfxStatus tracedEntry(OfxPluginEntryPoint* entry, const char* action, const void* handle,
                      OfxPropertySetHandle inArgs, OfxPropertySetHandle outArgs);

// Raw arguments of the action running on this thread; null outside an action.
OfxPropertySetHandle currentInArgs();

// Starts the helper program from our bundle once per process and exchanges one message over a named pipe.
void checkHelperProcessOnce();

double milliseconds();  // steady clock

}  // namespace rmfx::probe
