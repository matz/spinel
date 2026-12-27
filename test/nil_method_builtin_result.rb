# A NilClass method with a builtin's name beside calls on the result of a
# builtin call, on values that are never nil and on an object.
class NilClass
  def [](a = 1) = a
  def length(a = 1) = a
  def empty?(a = 1) = a
  def include?(a = 1) = a
  def upcase(*a) = a
end

class Thing; end
Pair = Struct.new(:a, :b)

class Holder
  def initialize = @text = "held"
  def cut = @text[0, 2]
end

def thing(i) = i > 0 ? Thing.new : nil
def pair(i) = i > 0 ? Pair.new(1, 2) : nil
def go(o, name) = o.send(name)
def cut(e) = e.message[0, 4]

p cut(RuntimeError.new("abcdef"))
puts RuntimeError.new("abcdef").message[0, 40]
puts "in #{RuntimeError.new("abcdef").message[0, 3]}"
x = "abcdef"
n = 13
p x[1], x[1..2], x["cd"], x[/c./], n[0], n[0, 2]
p x.upcase[1], 5.to_s[0], Holder.new.cut

p go(thing(0), :length), go(pair(0), :length), go(pair(1), :length)
p((go(thing(1), :length) rescue $!.class))
p thing(0).length, pair(0).length(5), pair(1).length

p x[7, 1].empty?, x[1, 1].empty?
p x[7, 1].include?("b"), x[1, 1].include?("b")
p x[7, 1].upcase, x[1, 1].upcase
p x[7, 1][2], x[1, 2][1]
