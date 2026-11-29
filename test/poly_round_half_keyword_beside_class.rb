# round with only the half: keyword (and with a digit count beside it) on a
# poly receiver that holds a program class's object defining round and a
# Float or an Integer: the class's method, or the number rounded in that mode.
# The keyword hash was read as the digit count and the C did not build.
class Foo
  def round(*args, half: :none) = [args, half]
end
x = [Foo.new, 2.5][ARGV.size]
y = [2.5, Foo.new][ARGV.size]
z = [3.25, Foo.new][ARGV.size]
w = [7, Foo.new][ARGV.size]
p x.round(half: :even)
p y.round(half: :even)
p y.round(half: :up), y.round(half: :down)
p z.round(1, half: :even)
p x.round(2), y.round(2)
p w.round(half: :even)
begin
  p y.round(half: :bogus)
rescue ArgumentError => e
  p e.message
end
