# A walk that answers its receiver (reverse_each, each_with_index), handed
# the method's own block on an Array typed only after the forward desugar
# (an empty [] in an ivar): the enumerable driver ran it, but the call was
# typed as no answer, so its value read nil where CRuby answers the Array.

class Box
  def initialize = @items = []

  def rev(&b)
    r = @items.reverse_each(&b)
    r
  end

  def ewi(&b)
    r = @items.each_with_index(&b)
    r.size
  end
end

bx = Box.new
p bx.rev { |x| x }
p bx.ewi { |x, i| x }
