# A Range whose ends a class method answers through a chain of calls is
# typed only once those calls are, and is taken for an Integer Range
# meanwhile. min_by was lowered onto the Integer Range's form then and
# refused (NoMethodError at compile time), and the block parameters of
# step and each were bound as Integers, before the Range came out a Range
# of the program's objects. Both now wait for the ends.
require "date"
require "set"

class W
  include Comparable
  attr_reader :n

  def initialize(n) = (@n = n)
  def <=>(o) = n <=> o.n
  def succ = W.new(n + 1)
  def +(k) = W.new(n + k)

  class << self
    def civil(n) = from_n(n)
    def from_n(n) = __send__(:raw, n)

    private

    def raw(n) = new(n)
  end
end

# both ends typed late
r = W.civil(1)..W.civil(5)
p r.min_by(&:n).n
p r.max_by { |w| -w.n }.n
r.step(2) { |w| print w.n, " " }
puts
r.each { |w| print w.n }
puts
p r.find { |w| w.n > 2 }.n
p r.any? { |w| w.n == 5 }
p r.minmax_by(&:n).map(&:n)

# one end typed already, the other late
mixed = W.new(1)..W.civil(5)
p mixed.min_by(&:n).n
mixed.step(2) { |w| print w.n, " " }
puts

# endless, its begin typed late
open = W.civil(1)..nil
open.step(2) { |w| break if w.n > 5; print w.n, " " }
puts

# Guards: the copies that walk any Range's each still take an endless one
# at once (its member Array cannot be listed), so a block's break stops
# the walk
ends = (W.civil(1)..)
p ends.each_with_object([]) { |w, a| break a if w.n > 3; a << w.n }
p (W.civil(1)..).count { |w| break 7 if w.n == 3; true }
mm = (W.civil(1)..).minmax_by
p mm.class, mm.size

# Guards: the rewrites that walk any Range's members (to_a ahead of a
# blockless cycle, % without a block onto step, to_set) still serve these
cyc = W.civil(1)..W.civil(3)
p cyc.cycle.first(4).map(&:n)
days = Date.new(2024, 1, 1)..Date.new(2024, 1, 5)
p days.cycle.first(6).size
p days.to_set.size
p (days % 2).map(&:day)

# a Date Range's inject keeps the block's Float sum (the accumulator was
# typed an Integer from the Range's early Integer typing, and truncated it)
p days.inject(0) { |s, d| s + d.day / 2.0 }

# Guard: cycle keeps its walk on a Range whose ends are untyped at first,
# and so does an endless one (no member Array to list)
(Date.new(2024, 1, 1)..).cycle { |d| break if d.day > 3; print d.day }
puts
