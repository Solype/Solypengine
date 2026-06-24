#pragma once

class Asset
{
public:
    virtual ~Asset() = default;
    virtual bool is_valid() const = 0;
};
