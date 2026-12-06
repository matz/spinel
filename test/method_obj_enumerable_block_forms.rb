# An Enumerable method written in Ruby (builtins/enumerable.rb) called with
# a block through a Method object answers as the direct call does.

a = [3, 1, 2]
h = { a: 3, b: 1, c: 2 }

p a.method(:min_by).call { |x| -x }
p h.method(:min_by).call { |k, v| v }
p a.method(:max_by).call { |x| -x }
p h.method(:max_by).call { |k, v| v }
p a.method(:group_by).call { |x| x.odd? }
p h.method(:group_by).call { |k, v| v.odd? }
p a.method(:partition).call { |x| x > 1 }
p h.method(:partition).call { |k, v| v > 1 }
p a.method(:max_by).call(2) { |x| -x }
p a.method(:filter_map).call { |x| x * 2 if x > 1 }

# without a block, the Enumerator
p a.method(:min_by).call.class
p h.method(:partition).call.class

# the same Method called twice, and a Method handed to a method
m = a.method(:min_by)
p m.call { |x| x }
p m.call { |x| -x }
def call_it(m) = m.call { |x| -x }
p call_it([5, 9].method(:min_by))

# a Proc given with &, an Enumerator receiver, and bind_call
pr = proc { |x| x }
p [2, 1].method(:max_by).call(&pr)
p [4, 5, 6].each.method(:min_by).call { |x| -x }
p Array.instance_method(:max_by).bind_call([7, 8]) { |x| -x }

# a receiver known only at run time
[[3, 1, 2], { a: 3, b: 1 }].each do |v|
  p v.method(:min_by).call { |x| x.is_a?(Array) ? x[1] : -x }
  p v.method(:partition).call { |x| x.is_a?(Array) ? x[1].odd? : x.odd? }
end
