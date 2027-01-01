# spinel: share
# Hash#<=> is Object's: 0 where the two are ==, which asks the values' own ==.
# No other operator and no boxed receiver belongs in this file: either keeps that
# == reachable by itself and hides the bug.

class Eq
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o) = o.is_a?(Eq) && n % 10 == o.n % 10
end

class Cmp
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = o.is_a?(Cmp) ? (n % 10) - (o.n % 10) : nil
end

p({ 1 => Eq.new(1) } <=> { 1 => Eq.new(11) })
p({ 1 => Eq.new(1) } <=> { 1 => Eq.new(2) })
p({ 1 => Cmp.new(4) } <=> { 1 => Cmp.new(14) })
p({ 1 => Cmp.new(4) } <=> { 1 => Cmp.new(5) })
