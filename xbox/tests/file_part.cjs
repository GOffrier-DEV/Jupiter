// cuts the reader out of src/games_files.h for file_test.cpp
const fs = require("fs"), s = fs.readFileSync(__dirname + "/../src/games_files.h", "utf8"), i = s.indexOf("struct File "), j = s.indexOf("struct Png {");
fs.writeFileSync(__dirname + "/../build/file_part.h", s.slice(i, j));
