# A block with an optional, a rest or a post given to a builtin iterator of a builtin's subclass
class Str < String; end
def wrap(s) = s.gsub(/b/) { |m = "z"| m + "!" }
p wrap(Str.new("abc"))
p Str.new("abc").sub(/b/) { |m = "z"| m + "!" }
p Str.new("abc").gsub(/b/) { |m, n = "z"| m + n }
p Str.new("abc").gsub("b") { |*m| m.inspect }
s = Str.new("abcb")
s.gsub!(/b/) { |m = "z"| m + "!" }
p s
s.sub!(/b/) { |m = "z"| m + "?" }
p s
Str.new("ab").each_char { |m = "z"| p m + "!" }
Str.new("ab").each_byte { |m, n = 3| p [m, n] }
Str.new("ab\ncd").each_line(chomp: true) { |*m| p m }
Str.new("ab").scan(/./) { |m = "z"| p m + "!" }
Str.new("abab").scan(/(a)(b)/) { |m, n = 2, o = 3| p [m, n, o] }
Str.new("ab").tap { |m = 1| p m, m.class }
Str.new("ab").then { |m = 1| p m.class }

class Arr < Array; end
a = Arr.new([1, 2])
a.each { |x = 3| p x }
a.each { |x, y = 3| p [x, y] }
a.each { |*x, y| p [x, y] }
p a.map { |x, *y| [x, y] }
p a.select { |x = 0| x > 1 }
a.each_with_index { |x, i = 9, z = 3| p [x, i, z] }
a << [3, 4]
a.each { |x, y = 5| p [x, y] }
a.each { |*x| p x }
p a.each_slice(2) { |x, y = 5| p [x, y] }.class
p a.tap { |x, y = 7| p [x, y] }.class

class Hsh < Hash; end
h = Hsh.new
h[1] = 2
h[:a] = "b"
h.each { |k, v = 3| p [k, v] }
h.each { |k = 3| p k }
p h.map { |k, v, z = 3| [k, v, z] }
p h.fetch(5) { |k = 9| k }
p h.select { |k, v = 1| v == 2 }
p h.any? { |k, (v, w), z| z }

class Own < Array
  def each = yield(1, 2, 3)
end
Own.new([5]).each { |x, y = 0, *z| p [x, y, z] }
class Base < Array; end
class Under < Base
  def each = yield(7, 8)
end
[Base.new([5]), Under.new([6])].each { |o| o.each { |x, y = 0| p [x, y] } }
[Arr.new([1, 2])].each { |x, y = 3| p [x, y] }
[Arr.new([1, 2])].each { |x, *y| p [x, y] }
[Arr.new([1, 2])].each { |x, y| p [x, y] }
[Arr.new([1, 2])].each { |x = 1| p x.class }
p Arr.new([5, 6]).then { |x, y = 3| [x, y] }
p Arr.new([5, 6]).then { |x, y| [x, y] }
def each_of(l) = l.each { |x, y = 4| p [x, y] }
each_of(Arr.new([1, 2]))
each_of([[1, 2], 3])
each_of(Arr.new([[1, 2], 3]))
b = Arr.new
b.each { |x, y = 1| p [x, y] }
b << "s"
b.each { |x, y = 1| p [x, y] }
p Arr.new([3, 1, 2]).sort_by { |x, y = 0| -x }, Arr.new([3, 1]).inject { |s, x = 2| s + x }
p Arr.new([3, 1]).each_with_object([]) { |x, acc, z = 2| acc << [x, z] }
p Arr.new([3, 1]).fetch(9) { |i = 2| i }
p Arr.new([3, 1]).delete(9) { |i = 2| i }
