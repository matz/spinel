# A class or module body with rescue, else or ensure clauses runs its
# statements where it stands, as a plain body does, with the handler
# around them: output, constants, nested classes, mixins and the defs
# a later call reaches.
module M
  def mm = "mm"
end
class A
  include M
  K = 5
  puts "a body #{K}"
  def go = "go"
  raise ArgumentError, "bad"
  puts "not here"
rescue ArgumentError => e
  puts "rescued #{e.message}"
  p self
else
  puts "else"
ensure
  puts "ensure A"
end
a = A.new
p a.go, a.mm, A::K

class B
  puts "b body"
  class Inner
    puts "inner"
  end
  def self.s = "s"
rescue => e
  p e
else
  puts "b else"
ensure
  puts "b ensure"
end
p B.s, B::Inner.new.class

module N
  X = 1
  def self.n = X
  raise ArgumentError
rescue ArgumentError
  puts "N rescued"
end
p N.n

# a class method two classes define, one in a body with rescue
module E; end
class Item
  def self.tw = "i"
end
p Item.tw
class Risky
  extend E
  def self.tw = "r"
  raise "boom" if ARGV.size > 99
rescue => e
  p e
end
p Risky.tw
