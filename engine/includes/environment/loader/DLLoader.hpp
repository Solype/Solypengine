/*
** EPITECH PROJECT, 2024
** arcade
** File description:
** DLLoader
*/

#include <iostream>
#include <memory>
#include <exception>

#ifndef DLLOADER_HPP_
    #define DLLOADER_HPP_

namespace DLLdr {

    // The platform's shared library calls (dlopen or LoadLibrary), in
    // DLLoader.cpp so <windows.h> stays out of every header. open_library
    // prints the reason and returns nullptr on failure.
    namespace detail {
        void *open_library(std::string const &filename);
        void close_library(void *lib);
        void *find_symbol(void *lib, std::string const &name);
    }

    // Lets libraries loaded from now on find the libraries they link
    // against in `dir` too (plugins linking other plugins, games linking
    // plugins). Windows only: SetDllDirectory, which keeps PATH (MinGW's
    // runtime DLLs) in the search. Elsewhere a no-op, the libraries carry
    // their own RPATH ($ORIGIN, see plugins/CMakeLists.txt).
    void add_search_directory(std::string const &dir);

    template<typename T>
    class DLLoader {
        public:
            DLLoader();
            ~DLLoader();

            void open(std::string const &);
            void close(void);
            std::unique_ptr<T> getSym(std::string const &);

        protected:
            void *m_lib;
    };

    enum DLLoaderExcepId {
        LibNotOpened,
        SymNotFound,
        SymTypeMismatch
    };

    class DLLoaderException : public std::exception {
        public:
            const char *what(void) const noexcept override;
            DLLoaderException(DLLoaderExcepId);
        private:
            DLLoaderExcepId m_id;
    };
}

#include "DLLoader.tpp"

#endif /* !DLLOADER_HPP_ */
