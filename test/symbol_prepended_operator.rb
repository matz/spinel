# A comparison a module prepended to Symbol defines is ahead of Symbol's own
module Longest
  def <=>(o) = [super(o), to_s.length - o.to_s.length]
end
class Symbol
  prepend Longest
end
def c(a, b) = a <=> b
p c(:aaa, :b)
p(:b <=> :cc)
p c(1, 2)
