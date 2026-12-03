# A yielding method whose boxed receiver's `each { |x| yield x }` may hold
# a collector's Enumerator: the block is also handed on as a proc, and its
# yield still reaches the block the method's caller gives.
class Walker
  def initialize(a) = @a = a

  def walk
    @a.each { |x| yield x }
  end
end

p Walker.new([1, 2]).walk { |x| x * 10 }
p Walker.new([1, 2, 3].map).walk { |x| x * 10 }
p Walker.new([3, 1, 2].select).walk { |x| x.odd? }
p Walker.new(nil.to_a).walk { |x| x }
m = [5, 6].flat_map
m = :sym if ARGV.size > 99
p m.each { |x| [x, x] }
