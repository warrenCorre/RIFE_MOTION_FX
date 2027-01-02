#pragma once

// Log of what Resolve gives the plugin and what the plugin did. The detailed part is the host probe of docs/HOST_PROBE.md,
// kept until the Color page (case 7) has been measured.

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

// The first value of a whole-number property. False when the host does not supply it.
bool readInt(OfxPropertySetHandle props, const char* name, int& value);

// The first value of a text property; empty when the host does not supply it.
std::string readString(OfxPropertySetHandle props, const char* name);

// Property values as text, comma separated; "none" when the host does not supply the property.
std::string intProp(OfxPropertySetHandle props, const char* name);
std::string doubleProp(OfxPropertySetHandle props, const char* name);
std::string stringProp(OfxPropertySetHandle props, const char* name);

// Wraps the plugin's entry point to record each action and its raw arguments.
OfxStatus tracedEntry(OfxPluginEntryPoint* entry, const char* action, const void* handle,
                      OfxPropertySetHandle inArgs, OfxPropertySetHandle outArgs);

// Raw arguments of the action running on this thread; null outside an action.
OfxPropertySetHandle currentInArgs();

double milliseconds();  // steady clock

}  // namespace rmfx::probe
