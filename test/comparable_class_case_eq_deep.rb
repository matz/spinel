# spinel: share
# `Node === o` in a <=> reads the operand's class and asks no ==, so a chain of
# == through Comparable nests as deep as the program's own calls do, past the
# depth of the catch stack the recursion guard of an == in a <=> stands on.
class Node
  include Comparable
  attr_reader :v, :nxt
  def initialize(v, nxt)
    @v = v
    @nxt = nxt
  end

  def same_tail?(o) = nxt.nil? ? o.nxt.nil? : nxt == o.nxt

  def <=>(o)
    return nil unless Node === o
    c = v <=> o.v
    return c if c && c < 0
    same_tail?(o) ? 0 : 1
  end
end

def list(n, last = 0)
  a = nil
  n.times { |i| a = Node.new(i == 0 ? last : i, a) }
  a
end

p list(3) == list(3), list(3) == list(4), list(3) == 3
p list(1100) == list(1100)
p list(1100) == list(1100, 1)
