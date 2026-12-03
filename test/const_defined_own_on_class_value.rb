# const_defined? and const_get of a name written out on a class value known
# only at run time (a parameter, a local, an element), with the inherit
# flag false, nil, true or a value: each class the value can be answers
# as the call on its constant does.
module Base
  LIMIT = 7
  class Inner; end
end

module Own
  include Base
  NAME = "own"
end

class Top
  TOPC = 3
end

class Sub < Top
  SUBC = 4
end

def d1(m) = m.const_defined?(:LIMIT)
def d2(m) = m.const_defined?(:LIMIT, false)
def d3(m, i) = m.const_defined?(:LIMIT, i)
def d4(m) = m.const_defined?("TOPC", nil)
def g1(m) = (m.const_get(:LIMIT) rescue $!.message)
def g2(m) = (m.const_get(:LIMIT, false) rescue $!.message)
def g3(m, i) = (m.const_get(:LIMIT, i) rescue $!.message)
def g4(m, i) = (m.const_get(:Inner, i) rescue $!.message)
def g5(m) = (m.const_get(:TOPC, false) rescue $!.message)

[Base, Own, Top, Sub].each do |m|
  p [m, d1(m), d2(m), d3(m, false), d3(m, true), d3(m, nil), d3(m, 1), d4(m)]
  p [m, g1(m), g2(m), g3(m, false), g3(m, true), g3(m, nil)]
  p [m, g4(m, false), g4(m, :yes), g5(m)]
end

def s1(m) = m.const_defined?(:String, false)
def s2(m, i) = m.const_defined?(:String, i)
[Object, Comparable, Own, Sub].each do |m|
  p [m, s1(m), s2(m, false), s2(m, true)]
end

vals = [Own, Sub, 5]
vals.each do |v|
  p((v.const_defined?(:LIMIT, false) rescue $!.class))
  p((v.const_get(:SUBC, false) rescue $!.class))
end

m = Own
m = Sub if ARGV.size > 5
p m.const_defined?(:NAME, false)
p m.const_defined?(:LIMIT, false)
p((m.const_get(:LIMIT, false) rescue $!.message))
