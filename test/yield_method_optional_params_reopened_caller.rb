# a yielding method of Object or Kernel whose parameters are all optional,
# called without arguments from a method of a reopened builtin
class Object
  def cm(a = 0, &b) = [a, [1].map(&b)]
  def dep(a = 2, b = a + 1) = [a, b, yield]
  def kw(k: 5, j: k * 2) = [k, j, yield]
  def rest(*a, **o) = [a, o, yield]
  def num(a = 4) = a + yield
  def ask(a = 1) = block_given? ? yield(a) : a
  def eff(a = (puts "default"; 7)) = yield(a)
end

module Kernel
  def km(a = "k") = a + yield
end

class Array
  def go = [cm { 41 }, dep { 1 }, kw { 2 }, rest { 3 }]
  def n = num { 1 }
  def q = ask { |x| x + 1 }
  def e = eff { |x| x }
  def k = km { "m" }
end

class Hash
  def go = cm { 41 }
end

class Proc
  def go = num { 2 }
end

class Regexp
  def go = km { "r" }
end

p [].go, [].n, [].q, [].e, [].k
p({}.go, proc {}.go, /a/.go)
x = [[], {}, 1].first
p x.go
