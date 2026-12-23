# ...but not where the builtin would run the program's method: Hash#merge!
# converts its operand by Array#to_hash here, which the entry does not call,
# so the call raises rather than answer without it
class Array
  def to_hash = { z: 1 }
end
class Own
  def merge!(*a) = [:own, a]
end
def mb(o, *a) = o.merge!(*a)
p mb([{ a: 1 }, Own.new][1], 2)
begin
  p mb([{ a: 1 }, Own.new][0], [1]) == { a: 1, z: 1 }
rescue NoMethodError
  p true
end
