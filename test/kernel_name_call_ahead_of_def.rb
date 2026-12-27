# A bare call of a Kernel function's name runs the function until the
# program's own definition of the name has run, and that definition after.
class Integer
  def show = format("%d", 5)
end
puts 1.show
puts 2.show
class Numeric
  def format(*a) = "own"
end
puts 1.show

class String
  def draw = rand(1)
end
puts "a".draw
class String
  def rand(*) = "own"
end
puts "a".draw

# a program's class, one above it, a module and a class method
class Base; end
class K < Base
  def num = Integer("4")
  def list = [1, 2].map { |x| sprintf("%02d", x) }
  def count
    n = 0
    loop { n += 1; break if n > 3 }
    n
  end
  def self.made = sprintf("%d", 6)
end
k = K.new
p k.num, k.list, k.count, K.made
class K
  private def Integer(x) = "K#{x}"
end
p k.num, k.list, k.count, K.made
module Texts
  def sprintf(*a) = "text"
end
class Base
  include Texts
  def loop = 9
end
p k.num, k.list, k.count, K.made
class K
  def self.sprintf(*a) = "class"
end
p K.made

# one that may not run, and one that a later one replaces
class Cond
  def show = String(1)
end
p Cond.new.show
if ARGV.size > 5
  class Cond
    def String(x) = "never"
  end
end
p Cond.new.show
if ARGV.empty?
  class Cond
    def String(x) = "first"
  end
end
p Cond.new.show

# a subclass's own
class Up
  def show = sprintf("%.1f", 1.5)
end
p Up.new.show
class Down < Up
  def sprintf(*a) = "down"
end
p Up.new.show, Down.new.show

# Object's, with a super
class U
  def go = print("x", "\n")
end
U.new.go
class Object
  def print(*a) = super("<", *a)
end
U.new.go
