# A method the program adds to Enumerable is copied to each class that
# includes Enumerable. In a class with no each, the method's call of each
# (or of an Enumerable method that runs each) raises NoMethodError when it
# runs, and the program builds when only other receivers call the method.
require "set"

module Enumerable
  def minimum(key) = map(&key).min
  def index_of
    result = {}
    each { |e| result[yield(e)] = e }
    result
  end
  def many?
    cnt = 0
    if block_given?
      any? do |e|
        cnt += 1 if yield(e)
        cnt > 1
      end
    else
      any? { (cnt += 1) > 1 }
    end
  end
  def without(*els) = reject { |e| els.include?(e) }
  def sole_or_nil = (return if none?; first)
  def in_order(key, series) = group_by(&key).values_at(*series).compact.flatten(1)
  def has(x) = include?(x)
  def total = sum(note(10))
  def made = each(&make)
  def make
    puts "make"
    proc { |e| e }
  end
  def own_each = self.each { |e| p e }
  def head = first
  def listed = to_a
  def unknown = no_such_name
end

def note(v)
  puts "arg #{v}"
  v
end

# A class with no each. Nothing calls the methods on it at first.
class Bag
  include Enumerable
  def initialize = (@m = [3, -1])
  def size = @m.size
end

# A send with a computed name on a receiver of no one type can call the
# methods on a Bag, so the copies for Bag are compiled.
class Forward
  def initialize(t) = @t = t
  def method_missing(name, ...) = @t.public_send(name, ...)
  def respond_to_missing?(name, priv = false) = true
end
NAMES = %w[a b].to_set

p [3, -1].minimum(:abs), [3, -1].index_of { |e| e.abs }, [3, -1].many?, [3, -1].many? { |e| e > 0 }
p [3, -1, 4].without(3), [7].sole_or_nil, [[1, :a], [2, :b]].in_order(:last, [:b, :a]), [1, 2, 3].has(2), [1, 2, 3].total
p [5, 6].head, [5, 6].listed
p (1..3).minimum(:abs), { a: 1 }.many?, NAMES.without("a").to_a
p Forward.new([1, 2]).size, Forward.new(Bag.new).size

# With each: the methods run
class Shelf
  include Enumerable
  def initialize(*m) = @m = m
  def each(&b) = @m.each(&b)
end
s = Shelf.new(3, -1, 4)
p s.minimum(:abs), s.many?, s.without(3), s.has(4), s.sole_or_nil

# The message has the class of the instance, a subclass here
class Crate < Bag
end
begin
  Crate.new.without(1)
rescue NoMethodError => e
  puts e.message
end

# On the class with no each, each method raises when it runs, after the
# arguments and a `&` argument have run. A bare
# `first` or `to_a` raises for each too; a name nothing defines is a
# NameError.
b = Bag.new
[
  -> { b.minimum(:abs) },
  -> { b.index_of { |e| e } },
  -> { b.many? },
  -> { b.many? { |e| e } },
  -> { b.without(3) },
  -> { b.sole_or_nil },
  -> { b.in_order(:abs, [1]) },
  -> { b.has(note(2)) },
  -> { b.total },
  -> { b.made },
  -> { b.own_each },
  -> { b.head },
  -> { b.listed },
  -> { b.unknown },
].each do |l|
  begin
    p l.call
  rescue NameError => e
    puts "#{e.class}: #{e.message}"
  end
end
