# A method a program adds to Enumerable or Comparable, called on a class
# that includes the module, where another class has a private method of
# the same name and a send with a computed name is in the program: the
# call runs the including class's copy of the module's method.
module Enumerable
  def minimum(key) = map(&key).min

  def index_of
    result = {}
    each { |e| result[yield(e)] = e }
    result
  end

  def total
    n = 0
    each { |e| n += e }
    n
  end

  def kind = self.class
end

module Comparable
  def near(o) = (self <=> o) == 0 ? :same : :other
end

class Forward
  def initialize(t) = @t = t
  def method_missing(name, ...) = @t.public_send(name, ...)
end

class Other
  def index_of(members) = members.size
  private :index_of
  def total(*) = 0
  private :total
  def kind(*) = 0
  private :kind
  def near(*) = 0
  private :near
  def all = [index_of([1]), total, kind, near]
end

class Shelf
  include Enumerable
  include Comparable
  attr_reader :m
  def initialize(*m) = @m = m
  def each(&b) = @m.each(&b)
  def <=>(o) = @m <=> o.m
end

class Deep < Shelf
end

x = Set.new([1])
p x.size
p [1].minimum(:abs)
p Forward.new([1, 2]).size
p Other.new.all

p Shelf.new(3, -1).index_of { |e| e.abs }
p Deep.new(3, -1).index_of { |e| e.abs }
p [3, -1].index_of { |e| e.abs }
p Shelf.new(3, 4).total, Deep.new(3, 4).total, [3, 4].total, (1..3).total
p Shelf.new(1).kind, Deep.new(1).kind, [1].kind
p Shelf.new(1).near(Shelf.new(1)), Shelf.new(1).near(Deep.new(2)), 3.near(3), "a".near("b")
