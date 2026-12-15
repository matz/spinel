# A builtin's reopened #to_s and #inspect that reach the builtin text through alias_method or a prepended module, or render other builtins
class Integer
  alias_method :orig_to_s, :to_s
  alias_method :orig_inspect, :inspect
  def to_s(*) = "<#{orig_to_s}>"
  def inspect = "i#{orig_inspect}"
end
module Brackets
  def inspect = "[#{super}]"
end
class Float
  prepend Brackets
end
class Range
  def to_s = "r(#{first}..#{last})"
end
class NilClass
  def to_s = "nil!#{[1, 2].first}"
end
class Symbol
  def inspect = "sym:#{to_s}"
end

vals = [42, nil, :ab, "str", 2.5]
vals.each do |v|
  puts v
  puts "#{v}"
  p v
  puts [v, "z"].inspect
  puts v.to_s
  puts v.inspect
end
x = [7, "s"].first
puts "#{x} #{x.succ}"
puts [x, x].inspect
r = [1..3, "z"].first
puts r
puts "#{r}"
puts r.to_s
