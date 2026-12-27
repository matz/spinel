# A method the program adds to Comparable that calls a top-level def of
# the program's (one taking a block here): String, Symbol, Time, Rational
# and Integer all answer it.
def y(v) = yield(v)
def z = yield
module Comparable
  def facts = [[self, "emi"][0].class.superclass, self.class.include?(Comparable), y(self.class.ancestors) { |v| v }.size, self.class < Numeric]
  def twice = z { 2 } * 2
end
p Rational(3, 4).facts, Time.at(0).facts, "s".facts, :s.facts, 3.facts
p "s".twice, :s.twice, Rational(1, 2).twice
