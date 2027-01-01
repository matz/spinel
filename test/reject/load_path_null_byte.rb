# CRuby raises ArgumentError: the file the path names up to the null byte is
# not the one it loads.
load "#{__dir__}/load_path_null_byte.rb\0.rb"
