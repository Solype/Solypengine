#pragma once
#include <algorithm>
#include "../SparseArray.hpp"

///////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////
//
// CONSTRUCTORS & DESTRUCTORS
//
///////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////

template <typename Component>
sparse_array<Component>::sparse_array() :
    _data()
{}



///////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////
//
// OPERATORS OVERLOAD
//
///////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////

template <typename Component>
typename sparse_array<Component>::reference_type sparse_array<Component>::operator[](size_t idx)
{
    ensure_size(idx);
    return _data.at(idx);
}

template <typename Component>
typename sparse_array<Component>::const_reference_type sparse_array<Component>::operator[](size_t idx) const
{
    static value_type const none;

    return idx < _data.size() ? _data[idx] : none;
}


///////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////
//
// ITERATORS
//
///////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////


template <typename Component>
typename sparse_array<Component>::iterator sparse_array<Component>::begin()
{
    return _data.begin();
}

template <typename Component>
typename sparse_array<Component>::const_iterator sparse_array<Component>::begin() const
{
    return _data.begin();
}

template <typename Component>
typename sparse_array<Component>::const_iterator sparse_array<Component>::cbegin() const
{
    return _data.cbegin();
}

template <typename Component>
typename sparse_array<Component>::iterator sparse_array<Component>::end()
{
    return _data.end();
}

template <typename Component>
typename sparse_array<Component>::const_iterator sparse_array<Component>::end() const
{
    return _data.end();
}

template <typename Component>
typename sparse_array<Component>::const_iterator sparse_array<Component>::cend() const
{
    return _data.cend();
}


///////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////
//
// SIZE
//
///////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////


template <typename Component>
typename sparse_array<Component>::size_type sparse_array<Component>::size() const
{
    return _data.size();
}

template <typename Component>
void sparse_array<Component>::ensure_size(size_type size)
{
    if (_data.size() <= size) {
        _data.resize(size + 1);
        _positions.resize(size + 1);
    }
}

// Checked through _positions rather than has_value(): operator[] hands out
// the optional itself, so a value can be set without going through here.
template <typename Component>
bool sparse_array<Component>::is_used(size_type pos) const
{
    return pos < _positions.size() && _positions[pos] < _used_indices.size()
        && _used_indices[_positions[pos]] == pos;
}

template <typename Component>
void sparse_array<Component>::mark_used(size_type pos)
{
    if (is_used(pos))
        return;
    _positions[pos] = _used_indices.size();
    _used_indices.push_back(pos);
}


///////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////
//
// INSERTION
//
///////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////


template <typename Component>
Component &sparse_array<Component>::insert_at(size_type pos, Component const& value)
{
    ensure_size(pos);
    _data[pos] = value;
    mark_used(pos);
    return _data[pos].value();
}

template <typename Component>
Component &sparse_array<Component>::insert_at(size_type pos, Component&& value)
{
    ensure_size(pos);
    _data[pos] = std::move(value);
    mark_used(pos);
    return _data[pos].value();
}

template <typename Component>
template <class... Params>
Component &sparse_array<Component>::emplace_at(size_type pos, Params&&... params)
{
    ensure_size(pos);
    _data[pos].emplace(std::forward<Params>(params)...);
    mark_used(pos);
    return _data[pos].value();
}


///////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////
//
// ERASE
//
///////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////


template <typename Component>
void sparse_array<Component>::erase(size_type pos)
{
    if (pos >= _data.size() || !_data[pos].has_value())
        return;

    _data[pos].reset();

    if (!is_used(pos))
        return;
    // Swap-and-pop: O(1), but the last used index takes pos's place, so
    // iteration order is not insertion order after an erase.
    size_type const slot = _positions[pos];
    size_type const last = _used_indices.back();
    _used_indices[slot] = last;
    _positions[last] = slot;
    _used_indices.pop_back();
}


///////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////
//
// GETTER
//
///////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////


template <typename Component>
typename sparse_array<Component>::size_type sparse_array<Component>::get_index(value_type const& opt) const
{
    auto it = std::find(_data.begin(), _data.end(), opt);
    return it != _data.end() ? std::distance(_data.begin(), it) : _data.size();
}

template <typename Component>
const std::vector<typename sparse_array<Component>::size_type>& sparse_array<Component>::used_indices() const
{
    return this->_used_indices;
}

template <typename Component>
bool sparse_array<Component>::contains(size_type pos) const
{
    return (pos < this->size() && this->_data[pos].has_value());
}
