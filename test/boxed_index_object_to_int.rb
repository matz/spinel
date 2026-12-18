# s[obj] and a[obj] on a String, Array or Symbol that may be an Integer: an
# object of the program indexes by its #to_int.
class Idx
  def to_int = 1
end
class Bad
end
class Wrong
  def to_int = "x"
end
s = "abcdef"
s = 1 if ARGV.size > 99
p s[Idx.new]
a = [10, 20, 30]
a = 1 if ARGV.size > 99
p a[Idx.new]
p((a[Bad.new] rescue [$!.class, $!.message]))
p((s[Bad.new] rescue [$!.class, $!.message]))
p((a[Wrong.new] rescue [$!.class, $!.message]))
y = :sym
y = 1 if ARGV.size > 99
p y[Idx.new]
p a.at(Idx.new) rescue p $!.class
