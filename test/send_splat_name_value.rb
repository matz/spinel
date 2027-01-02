# `send(*m)` of a value that is no Array: the name itself
def try
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

a = [3, 1, 2]
m = :sort
p a.send(*m)
p a.public_send(*m)
p a.__send__(*m)
m = "first"
p a.send(*m)
m = :map
p a.send(*m) { |x| x + 1 }
m = [:first, 2]
p a.send(*m)
m = :nope
try { a.send(*m) }
h = { first: 2 }
try { a.send(*h) }

def go(o, m) = o.send(*m)
p go([1, 2], :last), go([4, 5], [:first, 1]), go("abc", :upcase), go(5, :succ)

class Box
  def initialize(list)
    @list = list
    @name = :size
  end
  attr_reader :list
  def hi(n = 0, k: 1) = [n, k]
  def call(w) = send(*w)
  def held(w)
    @w = w
    send(*@w, k: 3)
  end
  def count = @list.send(*@name)
  def on_list(*a) = @list.send(*a)
end
b = Box.new([1, 2, 3])
p b.call(:hi), b.call([:hi, 4]), b.held(:hi), b.held([:hi, 7]), b.count

# a list held by an instance variable is the receiver itself, not a copy
p b.on_list(:push, 4), b.list, b.on_list(:delete_at, 0), b.list, b.on_list(:map).size
s = Box.new(%w[a b])
p s.on_list(:push, "c"), s.list, s.on_list(:join, "-")
@object = [1, 2, 3, 4]
p @object.send(*:map).size

# the class a splatted is_a? asks for, beside a class with an is_a? of its own
class Chk
  def initialize(v) = @v = v
  def is_a?(k) = @v.is_a?(k)
  def kind_of?(k) = @v.kind_of?(k)
  def instance_of?(k) = @v.instance_of?(k)
end
class Node; end
class Leaf < Node; end
def ask(o, *a)
  o.send(*a)
rescue => e
  "#{e.class}: #{e.message}"
end
[Chk.new(2), Leaf.new, [1], "s", :s, nil, 1.5, { a: 1 }, 1..2].each do |v|
  p [ask(v, :is_a?, Node), ask(v, :kind_of?, Integer), ask(v, :instance_of?, Leaf), ask(v, :is_a?, 3)]
  p ask(v, :is_a?), ask(v, :instance_of?, Array, 1)
end
p ask([1], :is_a?, Array), ask([1], :instance_of?, Integer), ask([1], :is_a?, Array, 2)
