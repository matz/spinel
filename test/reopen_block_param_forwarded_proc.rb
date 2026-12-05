# A block forwarder calls a reopened Hash#select, which has a `&b` it leaves
# alone, and a reopened Array#select, which calls its `&b`; the forwarder's
# own block is a proc or a literal block.
class Hash
  def select(&b) = [:reopened_select]
end
class Array
  def select(&b) = [:array_select, b.call(7)]
end
def lit_s(o, &b) = o.select(&b)
def lit_r(o, &b) = o.reject(&b)
def arr_s(o, &b) = o.select(&b)
pr = proc { |k, v = 0| p [k, v]; v > 1 }
p lit_s({ a: 1 }, &pr)
p lit_r({ a: 1, b: 2 }, &pr)
p lit_s({ a: 1 }) { |k, v| v > 1 }
x = 2
p lit_s({ a: 1 }) { |k, v| v > x }
n = 0
p lit_s({ a: 1 }) { |k, v| n += v; n }
p n
odd = proc { |i| i.odd? }
p arr_s([1, 2, 3], &odd)
p arr_s([1, 2, 3]) { |i| n += i; n }
p n
p({ a: 1 }.select { |k, v| n += 1; v })
p n
