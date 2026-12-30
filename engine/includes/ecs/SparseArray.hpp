#ifndef SPARSE_ARRAY_HPP
#define SPARSE_ARRAY_HPP

#include <vector>
#include <optional>


template <typename Component>
class sparse_array {
public:
    using value_type = std::optional<Component>;
    using reference_type = value_type&;
    using const_reference_type = value_type const&;
    using container_t = std::vector<value_type>;
    using size_type = typename container_t::size_type;
    using iterator = typename container_t::iterator;
    using const_iterator = typename container_t::const_iterator;

    sparse_array();
    sparse_array(sparse_array const &other) = default;
    sparse_array(sparse_array &&other) noexcept = default;
    ~sparse_array() = default;

    sparse_array& operator=(sparse_array const&) = default;
    sparse_array& operator=(sparse_array&&) noexcept = default;
    reference_type operator[](size_t idx);
    // Nothing past the end: unlike the other one, it never makes room, so that
    // several systems may read at once.
    const_reference_type operator[](size_t idx) const;


    iterator begin();
    const_iterator begin() const;
    const_iterator cbegin() const;
    iterator end();
    const_iterator end() const;
    const_iterator cend() const;


    size_type size() const;
    Component &insert_at(size_type pos, Component const&);
    Component &insert_at(size_type pos, Component&&);

    bool contains(size_type pos) const;

    template <class... Params>
    Component &emplace_at(size_type pos, Params&&... params);


    void erase(size_type pos);
    size_type get_index(value_type const&) const;

    const std::vector<size_type>& used_indices() const;

private:
    std::vector<size_type> _used_indices;
    // _positions[pos]: where pos sits in _used_indices, for O(1) erase.
    std::vector<size_type> _positions;
    container_t _data;
    void ensure_size(size_type size);
    bool is_used(size_type pos) const;
    void mark_used(size_type pos);
};

// Inclusion des définitions de la classe template
#include "templates/SparseArray.tpp"

#endif // SPARSE_ARRAY_HPP
