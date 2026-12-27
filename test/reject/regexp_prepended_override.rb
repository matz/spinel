# p and case/when reach a Regexp's inspect and === with no call that could
# raise, so a prepended module's override of either is refused.
module Loud
  def inspect = "LOUD"
end
class Regexp
  prepend Loud
end
p(/ab/)
