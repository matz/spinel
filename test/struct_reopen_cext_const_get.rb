# a program that reopens Struct and loads a C extension that reads constants
require "racc/parser"
class Struct
  def twice = size * 2
end
p Struct.new(:a).new(1).twice
