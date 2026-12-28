# `x.method(:m)` on a value of several kinds holds the method its class has
# where the Method is made: its own ahead of a superclass's that is defined
# again later, a module's copy, and in a class others inherit from.
def go(o) = o.method(:m).call

class Animal; def m = :animal1; end
class Dog < Animal; def m = :dog1; end
class Puppy < Dog; end
class Cat < Animal; end
a = [Dog.new, Puppy.new, Cat.new, Animal.new, 1, "s", nil]
b = a[ARGV.size]
early = b.method(:m)
a[0, 4].each { |o| p o.method(:m).call }
p go(a[ARGV.size]), go(a[ARGV.size + 1]), go(a[ARGV.size + 2])
class Animal; def m = :animal2; end
a[0, 4].each { |o| p o.method(:m).call }
p go(a[ARGV.size]), go(a[ARGV.size + 1]), go(a[ARGV.size + 2])
class Dog; def m = :dog2; end
a[0, 4].each { |o| p o.method(:m).call }
p go(a[ARGV.size]), go(a[ARGV.size + 1]), go(a[ARGV.size + 2])
class Cat; def m = :cat; end
a[0, 4].each { |o| p o.method(:m).call }
p go(a[ARGV.size]), go(a[ARGV.size + 1]), go(a[ARGV.size + 2])
p early.call

# a module's method, redefined in the module
module Greet; def hi(x) = [:hi1, x]; end
class Host; include Greet; end
class Guest < Host; end
c = [Host.new, Guest.new, 1, "s", nil]
d = c[ARGV.size]
p d.method(:hi).call(1), c[ARGV.size + 1].method(:hi).call(1)
module Greet; def hi(x) = [:hi2, x]; end
p d.method(:hi).call(2), c[ARGV.size + 1].method(:hi).call(2)

# a super below the method that is defined again
class Up; def v = :up1; end
class Down < Up; def v = [:down, super]; end
e = [Down.new, 1, "s", nil][ARGV.size]
p e.method(:v).call
class Up; def v = :up2; end
p e.method(:v).call

# a module included after the first capture
module Late; def w(*a) = [:late, *a]; end
class Old; def w(*a) = [:old, *a]; end
class New < Old; end
def show(o) = o.method(:w).call(3)
f = [New.new, 1, "s", nil][ARGV.size]
p show(f)
class New; include Late; end
p show(f)

begin
  a[ARGV.size + 4].method(:m)
rescue NameError => x
  puts x.message
end
