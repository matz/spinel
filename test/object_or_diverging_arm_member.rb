# An object value with a diverging alternative -- `x || throw(:t)`,
# `c ? x : raise(...)`, `x || return` -- read as an object: the alternative
# gives no value, and the object the other arm gives is what the call reads.
class Box
  attr_reader :v
  def initialize(v) = @v = v
end

def first_or_throw(a) = (a[0] || throw(:none)).v

def first_or_raise(a) = (a.empty? ? raise(ArgumentError, "empty") : a[0]).v

def first_or_return(a)
  (a[0] || (return -1)).v
end

D = Data.define(:x, :y)
def data_or_return(k)
  (k > 0 ? D.new(x: k, y: 2) : (return -3)).x
end

def find(a, k) = a.find { |b| b.v == k }
def found_or_throw(a, k) = (find(a, k) || throw(:none, :missing)).v

full = []
full << Box.new(7)
full << Box.new(8)
empty = []
empty << Box.new(0)
empty.clear

p catch(:none) { first_or_throw(full) }
p catch(:none) { first_or_throw(empty) }
p first_or_raise(full)
begin
  first_or_raise(empty)
rescue ArgumentError => e
  p e.message
end
p first_or_return(full)
p first_or_return(empty)
p catch(:none) { found_or_throw(full, 8) }
p catch(:none) { found_or_throw(full, 9) }
p data_or_return(4)
p data_or_return(0)
