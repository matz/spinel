# On nil, to_a and to_h of a variable that can hold an Enumerable object answer empty, and any other Enumerable method's error names it.
class E1
  include Enumerable
  def each = yield(1)
end
x = ARGV.size > 5 ? E1.new : nil
def t = (yield; puts "ok") rescue puts($!.message)
t { p x.to_a }
t { p x.entries }
t { p x.map { |v| v } }
t { p x.sort }
t { p x.first }
t { p x.to_set }
t { p x&.to_a }
t { p x.each_slice(2).to_a }
t { p x.include?(1) }
t { p x.inject(:+) }
t { p [*x] }
t { p Array(x) }
t { p x.to_a.size }
def m(y) = y.to_a
p m(x), x.to_h, m(E1.new)
class H1
  attr_accessor :e
  def list = e.to_a
  def names = e.map { |v| v.to_s }
end
h = H1.new
p h.list
t { h.names }
h.e = E1.new
p h.list, h.names
