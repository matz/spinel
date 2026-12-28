# A top-level def that a class's method calls runs on that object, so the
# names it calls are found in the object's class ahead of the top level's.
def log(m) = puts("top #{m}")
def helper = log("x")
def again = helper

class A
  def log(m) = puts("A #{m}")
  def run = helper
  def run_again = again
end
class B < A
  def log(m) = puts("B #{m}")
end
class Plain
  def run = helper
end
A.new.run
B.new.run
B.new.run_again
Plain.new.run
helper

# the arguments, the value and the block
def scale(x) = x + 1
def pair(x) = [scale(x), scale(x * 2)]
def each_one = yield(1)
def bumped = each_one { |x| return x + 1 }
class S
  def scale(x) = "#{x}!"
  def pairs = pair(3)
  def each_one = yield(10)
  def bump = bumped
end
p S.new.pairs, pair(3), S.new.bump, bumped

# names a class has by an attribute, an alias, define_method, a module, a
# Struct's member, and a class method
def label = "top"
def shown = "<#{label}>"
class Attr
  attr_reader :label
  def initialize = @label = "attr"
  def show = shown
end
class Aliased
  def other = "alias"
  alias label other
  def show = shown
end
class Defined
  define_method(:label) { "define_method" }
  def show = shown
end
module Named
  def label = "module"
end
class Mixed
  include Named
  def show = shown
end
Member = Struct.new(:label) do
  def show = shown
end
class Single
  def self.label = "class method"
  def self.show = shown
end
Made = Class.new do
  def label = "Class.new"
  def show = shown
end
one = Object.new
def one.label = "singleton"
def one.show = shown
puts Attr.new.show, Aliased.new.show, Defined.new.show, Mixed.new.show, Member.new("member").show,
     Single.show, Made.new.show, one.show, shown

# a super into a top-level def that calls itself
def down(n) = n == 0 ? [] : [n] + down(n - 1)
class Down
  def down(n) = super + [:a]
end
p Down.new.down(2), down(2)

# it stays private
begin
  A.new.helper
rescue NoMethodError => e
  puts e.message
end
