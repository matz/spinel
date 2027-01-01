# CRuby looks for the file in the current directory's lib, which the compiler
# does not know: a LoadError would be wrong.
$LOAD_PATH << "lib"
load "zz_reject_load.rb"
