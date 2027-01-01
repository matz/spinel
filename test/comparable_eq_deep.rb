# spinel: share
# Comparable's == on a long chain, whose <=> asks == of the next pair down by a
# method of its own: only the outermost == catches a repeated pair, so the
# depth has no limit of the catch stack's (1,024).
class Link
  include Comparable
  attr_reader :n, :rest
  def initialize(n, rest) = (@n = n; @rest = rest)
  def same_rest?(o) = rest == o.rest
  def <=>(o) = rest.nil? || same_rest?(o) ? n <=> o.n : 1
end

def chain(d, n)
  x = Link.new(n, nil)
  d.times { x = Link.new(0, x) }
  x
end

p chain(1_500, 1) == chain(1_500, 1)
p chain(1_500, 1) == chain(1_500, 2)
