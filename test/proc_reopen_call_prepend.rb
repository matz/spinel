# A prepended Proc#call answers in its own type, with `super` reaching the
# body, on the same paths; `yield` does not send it.
module Loud
  def call(*a) = "loud #{super}"
end
Proc.prepend(Loud)
g = proc { |x| x }
def forward(&blk) = blk.call(1)
def yield_by_name(&blk) = blk.yield(5)
p g.call(2)
p forward { |x| x }
p yield_by_name { |x| x }
p [g, 1][0].call(3)
