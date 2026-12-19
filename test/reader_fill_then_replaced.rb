# A reader's empty ivar one helper pushes Integers into and another
# replaces with Strings holds the Strings.
class C
  attr_reader :xs

  def initialize
    @xs = []
  end
end

def add(list) = list << 1
def swap(list) = list.replace(["s"])

c = C.new
add(c.xs)
swap(c.xs)
p c.xs
