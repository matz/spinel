# A reader's empty ivar a helper pushes Integers and a nil into keeps the
# nil.
class C
  attr_reader :xs

  def initialize
    @xs = []
  end
end

def add(list, v) = list << v

c = C.new
add(c.xs, 1)
add(c.xs, nil)
add(c.xs, 4)
p c.xs, c.xs.compact.sum, c.xs.include?(nil)
p c.xs.map { |e| e.nil? ? 0 : e + 1 }
