# A reader's ivar a helper pushes an Integer into, which a method of its
# class answers inside an Array literal or keeps through `||=`: a String
# pushed through either reaches it.
def fill(x) = x << 1

class A
  attr_reader :items

  def initialize
    @items = []
  end

  def lists = [@items]
end

class B
  attr_reader :items

  def initialize
    @items = []
  end

  def show
    $kept = (@items ||= [])
    nil
  end
end

a = A.new
fill(a.items)
a.lists[0] << "s"
p a.items

b = B.new
fill(b.items)
b.show
$kept << "t"
p b.items
