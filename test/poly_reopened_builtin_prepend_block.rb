# A prepended method with &blk over a yielding method of a reopened builtin
# (String, Array, Hash), called on a value of more than one class: the call's
# block reaches the prepended method.
module Around
  def try(&blk) = blk.call(self)
end
class String
  def try = yield(self)
  prepend Around
end
class Array
  def try = yield(self)
  prepend Around
end
class Hash
  def wrap = yield(size)
end
[1, "q", [2]].each do |o|
  p o.try { |x| x + (x.is_a?(String) ? "?" : [9]) } if [o.is_a?(String) || o.is_a?(Array), []][0]
end
[{ a: 1 }, 3].each { |o| p o.wrap { |n| n * 10 } if [o.is_a?(Hash), []][0] }
