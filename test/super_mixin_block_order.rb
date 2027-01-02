# `super(args, &expr)` into a method of an included or extended module: the
# arguments run, then the block expression, once, then the parent's defaults.
class Conv
  def initialize(name, value) = (@name = name; @value = value)
  def to_a = (puts "to_a #{@name}"; @value)
  def to_hash = (puts "to_hash #{@name}"; @value)
end
module Picks
  def self.pick(name) = (puts "pick"; proc { |*x| [name, x] })
end
module Mix
  def call(a, b = (puts "default"; 3), k: 0, &c) = [a, b, k, c.call(a)]
  def twice(a, b = (puts "default"; 3)) = [yield(a), yield(b)]
  def maybe(a, b = yield(8)) = [a, b]
  def never(*a, k: 0) = [a, k]
end
class Inc
  include Mix
  def call(v, h) = super(*v, **h, &Picks.pick(:p))
  def twice(v) = super((puts "arg"; v), &Picks.pick(:q))
  def maybe(v) = super(*v, &Picks.pick(:r))
  def never(h) = super(**h, &Picks.pick(:s))
end
class Ext
  extend Mix
  def self.call(v, h) = super(*v, **h, &Picks.pick(:p))
  def self.twice(v) = super((puts "arg"; v), &Picks.pick(:q))
  def self.maybe(v) = super(*v, &Picks.pick(:r))
  def self.never(h) = super(**h, &Picks.pick(:s))
end
one = Conv.new(:one, [1])
two = Conv.new(:two, [1, 2])
none = Conv.new(:none, [])
key = Conv.new(:key, { k: 5 })

i = Inc.new
p i.call(one, key)
p i.twice(4)
p i.maybe(one)
p i.maybe(two)
p i.never(key)
begin
  i.maybe(none)
rescue ArgumentError => e
  puts e.message
end

p Ext.call(one, key)
p Ext.twice(4)
p Ext.maybe(one)
p Ext.maybe(two)
p Ext.never(key)
begin
  Ext.maybe(none)
rescue ArgumentError => e
  puts e.message
end

# no method above: the operands run, then the NoMethodError
class Alone
  def lost(a) = super((puts "arg"; a), &Picks.pick(:t))
end
begin
  Alone.new.lost(1)
rescue NoMethodError => e
  puts e.class
end

# ...and a value that is no block is refused ahead of it
class Parent
end
class Heir < Parent
  def lost = super(1, &five)
  def five = (puts "five"; 5)
end
class Orphan
  def lost = super(1, &five)
  def self.lost = super(&Orphan.new.five)
  def five = (puts "five"; 5)
end
[-> { Heir.new.lost }, -> { Orphan.new.lost }, -> { Orphan.lost }].each do |f|
  f.call
rescue TypeError => e
  puts e.message
end
