# An instance method named new on a boxed receiver whose expression has
# effects runs the receiver once and calls the method.
class Foo
  def new = :mine
end
p [Foo.new, 1][0].new
p [Foo, 1][0].new.class
x = [Foo.new, 1][0]
p x.new
$n = 0
def pick
  $n += 1
  [Foo.new, Foo][$n % 2]
end
p pick.new.class
p pick.new
p $n
class String
  def new = :mine
end
p ["s", 1][0].new
class Array
  alias_method :new, :first
end
p [[4, 5], 2.5][0].new
