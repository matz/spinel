# obj.send(:name) where obj may be of several classes: a class that has Enumerable's or Comparable's method of the
# name answers with it, ahead of the top-level def, which is Object's private method.
class Walk
  include Enumerable
  def each
    yield 4
    yield 5
    self
  end
end

class SubWalk < Walk
end

class OwnFirst < Walk
  def first(*x) = [:own, x]
end

class NoFirst < Walk
  undef first
end

class Plain
end

class Ver
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(other) = n <=> other.n
end

def first(*x) = [:top, x]
def clamp(*x) = [:top_clamp, x.size]

def bare(t) = t.send(:first)
def one(t, a) = t.__send__(:first, a)
def rest(t, *a) = t.send(:first, *a)
def named(t, m, *a) = t.send(m, *a)
def within(t, a, b) = t.send(:clamp, a, b)

[[7, 8], Walk.new, SubWalk.new, OwnFirst.new, Plain.new, 3].each do |t|
  p bare(t)
  p one(t, 1)
  p rest(t, 1)
  p named(t, :first, 2)
end

[Ver.new(5), Ver.new(2), Plain.new].each do |t|
  r = within(t, Ver.new(1), Ver.new(3))
  p(r.is_a?(Ver) ? r.n : r)
end

[NoFirst.new, Walk.new].each do |t|
  p rest(t, 1)
rescue NoMethodError => e
  puts e.class
end

p first(1)
