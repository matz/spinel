module Loud; def size = 42; end
class Array; prepend Loud if ARGV.empty?; end
p [1].size
