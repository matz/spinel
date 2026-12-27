# clamp and between? called with no receiver in a class that includes
# Comparable run on self.
def clamp(a, b) = "top"

module Limits
  def limited(b) = clamp(b, b)
end

class Version
  include Comparable
  include Limits
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
  def inspect = "v#{n}"
  def at_least(b) = clamp(b, nil)
  def within(a, b) = clamp(a, b)
  def in_range(r) = clamp(r)
  def in?(a, b) = between?(a, b)
  def each_within(list) = list.map { |b| clamp(b, b) }
  def other(n) = n.instance_eval { clamp(1, 5) }
end

class Patch < Version
  private :clamp
  def sub(b) = clamp(b, b)
end

class Own < Version
  def clamp(a, b = nil) = "own"
end

Pair = Struct.new(:n) do
  include Comparable
  def <=>(o) = n <=> o.n
  def lim(b) = clamp(b, b).n
end

lo, mid, hi = Version.new(1), Version.new(3), Version.new(5)
p mid.at_least(hi), mid.within(lo, hi), hi.within(lo, mid), hi.in_range(lo..mid)
p mid.in?(lo, hi), hi.in?(lo, mid)
p mid.each_within([lo, hi]), mid.limited(hi), mid.other(9)
p Patch.new(3).sub(Patch.new(4)), Own.new(3).within(lo, hi), Own.new(3).limited(lo)
p Pair.new(3).lim(Pair.new(7)), clamp(1, 2)

begin
  mid.within(hi, lo)
rescue ArgumentError => e
  puts e.message
end
begin
  Patch.new(3).clamp(lo, hi)
rescue NoMethodError => e
  puts e.message
end
