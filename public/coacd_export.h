#ifndef COACD_EXPORT_H
#define COACD_EXPORT_H

#if defined(_WIN32) && !defined(COACD_STATIC)
#  if defined(_coacd_EXPORTS)
#    define COACD_API __declspec(dllexport)
#  else
#    define COACD_API __declspec(dllimport)
#  endif
#else
#  define COACD_API
#endif

#endif
