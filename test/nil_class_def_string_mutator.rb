# A String mutator on a value that may be nil, where the program's NilClass
# has a method of the name: nil runs that method, a String its own.
class NilClass
  def upcase! = self
  def downcase!(*) = 7
  def reverse! = self
  def scrub! = self
  def slice!(*a) = a.size
  def setbyte(i, v) = i + v
  def concat(*a) = "nil and #{a.size}"
  def prepend(*) = self
  def replace(s) = s
  def insert(i, s) = [i, s]
  def gsub!(*) = :gsub
  def clear = puts("nothing to clear")
end

# a local of the enclosing scope, as a statement and as a value
w = nil
[+"aB", nil].each do |x|
  w = x
  w.upcase!
  p w
  p w.downcase!
  p w.downcase!
  w.reverse!
  p w, w.reverse!
  p w.scrub!
  p w.slice!(0)
  p w.setbyte(0, 65), w
  p w.concat("c", "d")
  p w.prepend("<")
end

# a value that is neither
[+"ab", nil, 3].each do |x|
  w = x
  begin
    p w.upcase!
  rescue NoMethodError => e
    puts e.message
  end
end

# a parameter, in tail position and ahead of another statement
def tail_concat(s) = s.concat("q")
def tail_replace(s) = s.replace("q")
def tail_prepend(s) = s.prepend("q")
def tail_insert(s) = s.insert(1, "q")

def each_in_turn(s)
  s.concat("x")
  s.insert(0, "-")
  s.gsub!("a", "b")
  s.upcase!
  s.clear if s.nil?
  s
end

p tail_concat(+"ab"), tail_concat(nil)
p tail_replace(+"ab"), tail_replace(nil)
p tail_prepend(+"ab"), tail_prepend(nil)
p tail_insert(+"ab"), tail_insert(nil)
p each_in_turn(+"aab"), each_in_turn(nil)

# an instance variable
class Holder
  def initialize(s) = @s = s

  def go
    @s.replace("new")
    @s.upcase!
    @s
  end
end
p Holder.new(+"old").go, Holder.new(nil).go

# a frozen String still raises
def frozen_up(s)
  s.upcase!
  s
rescue FrozenError => e
  e.class
end
p frozen_up("ab".freeze), frozen_up(+"ab"), frozen_up(nil)
