# A multiple assignment whose value is used, with a right side that is an
# Integer or a Float that may be nil: the element was held as the plain
# number for the result, and its nil raised TypeError before the store.

class K
  def initialize(v) = (@a = 1; @b = 2.5; @v = v)
  def swap
    x = (@a, @b = [@v, :s][0], @v)
    p [@a, @b, x]
  end
end
K.new(3).swap
K.new(nil).swap

def pick(n) = n > 0 ? n : nil
def fpick(n) = n > 0 ? n * 0.5 : nil

[2, -1].each do |n|
  r = (a, b = pick(n), fpick(n))
  p [a, b, r]
  p((c, d = fpick(n), pick(n)))
  p [c, d]
end
