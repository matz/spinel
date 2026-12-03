# spinel: not-cruby -- the two declarations disagree and the compile is refused
# A --rbs return signature on a mixed-in module's reader beside an including
# class's own declaration of the ivar it reads: the two are checked against
# each other before the copy's ivar is pinned.
module M
  def items = @items
end
class C
  include M
  def initialize = @items = [1, 2]
end
class D
  include M
  def initialize = @items = ["a"]
end
p C.new.items, D.new.items
