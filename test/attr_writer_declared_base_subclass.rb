# An object of a subclass stored through an attr writer into an ivar
# declared as its base class: as a statement, through a chain of readers,
# as the value of the assignment, and by `||=`; and by a multiple
# assignment of the ivars inside a method. The C store had no cast from
# the subclass's struct to the base's and did not build.
class Node
  # @rbs @next: Node?
  # @rbs @prev: Node?

  attr_accessor :next, :prev

  def initialize
    @next = nil
    @prev = nil
  end

  def link(n, pr)
    @next, @prev = n, pr
  end
end

class Leaf < Node
end

class Twig < Node
end

a = Node.new
l = Leaf.new

a.next = l
p a.next.class

a.next.next = Twig.new
p a.next.next.class

v = (a.next.prev = Leaf.new)
p v.class, a.next.prev.class

c = Node.new
c.prev ||= Twig.new
c.prev ||= Leaf.new
p c.prev.class

d = Node.new
d.link(Leaf.new, Twig.new)
p d.next.class, d.prev.class
