#pragma once

namespace ubisum {

// Base of every service interface: no copies. Copying an interface by value
// would slice the object (keep only the base part), and every service is a
// single static object anyway (HLD section 19.1).
class Interface {
public:
    Interface(const Interface&) = delete;
    Interface& operator=(const Interface&) = delete;

protected:
    Interface() = default;
    ~Interface() = default;
};

} // namespace ubisum
