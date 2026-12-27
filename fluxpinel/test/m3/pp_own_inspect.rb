# pp lays out an Array, a Hash, a Range and a MatchData itself, where p and inspect run the inspect of the program
class Arr < Array; def inspect = "<A>"; end
class Hsh < Hash; def inspect = "<H>"; end
class Str < String; def inspect = "<S>"; end
a = Arr.new([1, Str.new("s")])
h = Hsh.new
h[:k] = a
one = [2]
def one.inspect = "<1>"
[a, h, one, [a, h], { a => one }].each do |v|
  pp v
  p v
  puts v.inspect
end
# an inspect that pp runs has p and inspect as ever
class Obj; def inspect = "O#{[Arr.new].inspect}"; end
pp Obj.new, [Obj.new, a]
class Array; def inspect = "[I]"; end
class Hash; def inspect = "{I}"; end
class Range; def inspect = "I..I"; end
class MatchData; def inspect = "MI"; end
[[1, [2]], { a: [1] }, 1..2, "a".match(/a/)].each do |v|
  pp v
  p v
end
require "pp"
pp a, h, one, [a, h]
puts a.pretty_inspect
