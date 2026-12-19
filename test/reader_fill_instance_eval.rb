# A reader's empty ivar a helper pushes an Integer into, then a String
# pushed through instance_eval: the Array holds both.
class A
  attr_reader :xs

  def initialize
    @xs = []
  end
end

def add(list) = list << 1

a = A.new
add(a.xs)
a.instance_eval { @xs << "q" }
p a.xs
