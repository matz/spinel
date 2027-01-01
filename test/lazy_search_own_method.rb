# A search the program defines on Enumerable or Enumerator::Lazy is not the
# builtin's on a lazy chain.
module Enumerable
  def find = :mine
  def any? = :mine_any
end
class Enumerator::Lazy
  def one? = :mine_one
end
e = Enumerator.new { |y| y << 1; y << 2 }
p e.lazy.find { false }, e.lazy.any? { false }, e.lazy.one? { false }
