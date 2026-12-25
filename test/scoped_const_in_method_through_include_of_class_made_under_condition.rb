# Reads in methods, a lambda and a module's method of a constant of a
# class made under a condition, whose one header includes a module: the
# module's constant comes ahead of the superclass's, as the include ran
# where the header did.
module A; X = :a; def am = :am; end
class Base; X = :base; end
class K < Base; include A; end if ARGV.size < 99
def f = K::X
p f
class Q; def g = K::X; def h = [K::X, K.new.am]; end
p Q.new.g, Q.new.h
pr = -> { K::X }
p pr.call
module Outer
  class In < Base; include A; end unless ARGV.size > 99
  def self.r = In::X
end
p Outer.r
def two = [K::X, ::K::X]
p two
