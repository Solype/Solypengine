#pragma once

#include <cstddef>
#include <functional>

namespace renderer {


class RenderId {
public:
    explicit RenderId(::std::size_t id) : _id(id) {}

    inline bool operator==(const RenderId& other) const { return _id ==  other._id; };
    inline ::std::size_t value() const { return _id; }

private:
    ::std::size_t _id;
};

class AssetId : public RenderId { public: explicit AssetId(::std::size_t id) : RenderId(id) {} };
class ObjectRenderId : public RenderId { public: explicit ObjectRenderId(::std::size_t id) : RenderId(id) {} };


class Asset
{
public:
    virtual ~Asset() = default;
    virtual bool is_valid() const = 0;
};

};

namespace std {
    template<> struct hash<renderer::AssetId> {
        ::std::size_t operator()(const renderer::AssetId& id) const {
            return ::std::hash<::std::size_t>{}(id.value());
        }
    };
}
