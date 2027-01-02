# The caller's block types the yield of an earlier version of a builtin class's method, which an alias keeps.
def text(x) = x.two { |y| y.to_s }
def half(x) = x.two { |y| y / 2.0 }
class Integer
  def two = yield(1)
end
class String
  def two = yield(1)
end
class Array
  def two = yield(first)
end
p text(4), half(4), text("s"), half("s"), text([5])

class Integer
  alias old_two two
  def two = [old_two { |q| q }]
end
class String
  alias old_two two
  def two = [old_two { |q| q }]
end
class Array
  alias old_two two
  def two = old_two { |q| q }
end
p text(4), half(4), text("s"), half("s"), text([5])
p 4.old_two { |q| q.to_s }, "s".old_two { |q| q }

# The yield in the middle of the method, and a class of the program's own.
class Integer
  def three = block_given? ? yield(3) : :none
end
class Own
  def two = (r = yield(1); r)
  def three = block_given? ? yield(3) : :none
end
def pair(x) = x.three { |y| [y, "k"] }
p pair(4), pair(Own.new), text(Own.new)

class Integer
  alias old_three three
  def three = [old_three { |q| q }]
end
class Own
  alias old_two two
  alias old_three three
  def two = [old_two { |q| q }]
  def three = [old_three { |q| q }]
end
p pair(4), pair(Own.new), text(Own.new)

# One call on a value of no fixed type beside one on a true, with blocks of two kinds.
def boxed_half(x) = [x][0].half { |y| y.to_s }
def one_half(x) = x.half { 1 }
class TrueClass
  def half = yield(2.5)
end
p boxed_half(true), one_half(true)
class TrueClass
  alias old_half half
  def half = old_half { |q| yield q }
end
p boxed_half(true), one_half(true)

# A version that keeps its block, called by the name and by its alias.
def seven(x) = x.third { |y| 7 }
class Symbol
  def third(&b) = b ? b.call(3) : :no
end
p seven(:q)
class Symbol
  alias old_third third
  def third = (yield(5); 2.5)
end
def text(x) = x.old_third { |y| "s#{y}" }
p text(:q), seven(:q)

# the first version answers its yield or, without a block, a Symbol
def maybe_pair(x)
  r = x.maybe { |y| [y, 1] }
  r
end
class Hash
  def both = [yield(2.5), yield({k: 1})]
  def maybe = block_given? ? yield(3) : :none
end
p maybe_pair({a: 1})
class Hash
  alias old_maybe maybe
  def maybe = [old_maybe { |q| q }]
end
p maybe_pair({a: 1})
p({a: 1}.old_maybe { :z })
p({a: 1}.old_maybe)
class Hash
  alias_method :kept_both, :both
  def both = [kept_both { |q| yield(q) }, yield(2.5)]
end
p({a: 1}.both { |y| y.to_s })

# One capture takes the Methods of Integers and of other values, and Integer's method alone is defined again
class Integer
  def first_kept = yield(1)
  alias old_first_kept first_kept
end
class Object
  def first_kept = yield(3)
end
kept = []
[7, "s"].each { |x| kept << x.method(:first_kept) }
class Integer
  def first_kept = yield(2)
end
kept.each { |m| p m.call { |v| v.to_s } unless m.receiver == 7 }
class Integer
  def middle_kept = yield(1)
  alias old_middle_kept middle_kept
end
class Object
  def middle_kept = yield(3)
end
kept = []
[7, Object.new, "s"].each { |x| kept << x.method(:middle_kept) }
class Integer
  def middle_kept = yield(2)
end
kept.each { |m| p m.call { |v| v.to_s } unless m.receiver == 7 }
class Integer
  def last_kept = yield(1)
  alias old_last_kept last_kept
end
class Object
  def last_kept = yield(3)
end
kept = []
["s", 7].each { |x| kept << x.method(:last_kept) }
class Integer
  def last_kept = yield(2)
end
kept.each { |m| p m.call { |v| v.to_s } unless m.receiver == 7 }
class Integer
  def several_kept = yield(1)
  alias old_several_kept several_kept
end
class Object
  def several_kept = yield(3)
end
kept = []
[7, :a, 2.5].each { |x| kept << x.method(:several_kept) }
class Integer
  def several_kept = yield(2)
end
kept.each { |m| p m.call { |v| v.to_s } unless m.receiver == 7 }
class Integer
  def none_kept = yield(1)
  alias old_none_kept none_kept
end
class Object
  def none_kept = yield(3)
end
kept = []
[7, nil].each { |x| kept << x.method(:none_kept) }
class Integer
  def none_kept = yield(2)
end
kept.each { |m| p m.call { |v| v.to_s } unless m.receiver == 7 }
