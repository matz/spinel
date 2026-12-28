# `+` on a value that is an Array with a block and an Enumerator without one
def pick(&b) = (b ? [1].map(&b) : [1].map) + [5]
p pick { |x| x + 1 }

def held(&b)
  r = b ? [1, 2].map(&b) : [1, 2].map
  r + [5]
end
p held { |x| x + 1 }, held.class

class List < Array
  def map(&b) = super + [5]
end
p List.new([1, 2]).map { |x| x + 1 }

module More
  def map(&b)
    r = super
    r + [6]
  end
end
class Walk
  include Enumerable
  include More
  def each
    yield 1
    yield 2
  end
end
p Walk.new.map { |x| x + 1 }

# an Enumerator's is still a chain
e = [1, 2].each
p (e + [3]).to_a, (e + [3]).class
