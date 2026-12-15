# Patch applicata ai sorgenti FLTK dopo il download (eseguita nella cartella dei sorgenti).
#
# FL/math.h ridefinisce rint() e copysign() per tutti i compilatori Windows non-MinGW.
# Da Visual Studio 2013 (_MSC_VER 1800) queste funzioni esistono già in <math.h>, e MSVC
# 19.5x (Visual Studio 2026) tratta copysign come intrinseca: la ridefinizione genera
# l'errore C2169. Limitiamo quindi le definizioni ai vecchi compilatori MSVC.
set(_file "FL/math.h")
file(READ "${_file}" _content)

set(_old "#  if (defined(_WIN32) || defined(CRAY)) && !defined(__MINGW32__)\n")
set(_new "#  if (defined(_WIN32) || defined(CRAY)) && !defined(__MINGW32__) && !(defined(_MSC_VER) && _MSC_VER >= 1800)\n")

string(FIND "${_content}" "${_new}" _already)
if(_already EQUAL -1)
  string(FIND "${_content}" "${_old}" _pos)
  if(_pos EQUAL -1)
    message(FATAL_ERROR "patch_fltk.cmake: testo atteso non trovato in ${_file}")
  endif()
  string(REPLACE "${_old}" "${_new}" _content "${_content}")
  file(WRITE "${_file}" "${_content}")
endif()
