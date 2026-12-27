# A constant written with new on a class value that may be Struct, then
# reopened by a class header, beside a namesake constant in another
# module: the header's class is the Struct the write makes.
module M
  Pair = 2
end
module S
  k = Struct
  k = nil if ARGV.size > 99
  Pair = k.new(:a, :b)
  class Pair
    def self.both(v) = new(v, v)
  end
end
p S::Pair.both(4).sum
p S::Pair.both(3).to_a
p S::Pair.new(1, 2)
p S::Pair.ancestors.take(3)
p M::Pair
