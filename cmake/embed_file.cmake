# A file as a C++ array: cmake -DIN=file -DOUT=file.cpp -DNAME=array -P embed_file.cmake
file(READ "${IN}" hex HEX)
string(REGEX REPLACE "(................................................................)" "\\1\n" hex "${hex}")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," hex "${hex}")
file(WRITE "${OUT}" "extern const unsigned char ${NAME}[];\nconst unsigned char ${NAME}[] = {\n${hex}\n};\n")
