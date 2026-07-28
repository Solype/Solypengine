/*
** EPITECH PROJECT, 2024
** poolD11
** File description:
** IDirectoryLister
*/

#include "environment/directorylister/IDirectoryLister.hpp"
#include <cstring>

const char *IDirectoryLister::OpenFailureException::what(void) const noexcept
{
    return strerror(errno);
}

const char *IDirectoryLister::NoMoreFileException::what(void) const noexcept
{
    return "End of stream";
}
