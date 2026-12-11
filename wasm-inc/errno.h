/* Flex pokes errno while scanning. util.c owns the variable.
   Nothing on the page reads it. */
#pragma once
extern int errno;
#define EINTR 4
