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
    sparse_array(sparse_array const &other);
    sparse_array(sparse_array &&other) noexcept;
    ~sparse_array() = default;

    sparse_array& operator=(sparse_array const&);
    sparse_array& operator=(sparse_array&&) noexcept;
    reference_type operator[](size_t idx);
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
    container_t _data;
    void ensure_size(size_type size);
};

// Inclusion des définitions de la classe template
#include "templates/SparseArray.tpp"

#endif // SPARSE_ARRAY_HPP
