# A walk that hands its block on to the same method of its children, yields to it,
# and answers an Enumerator without one: a call with a block written as a statement
# was refused, as no copy of the method could be laid in its place.
class Node
  attr_reader :kids

  def initialize(kids)
    @kids = kids
  end

  def walk(&block)
    return enum_for(:walk) unless block_given?
    called = false
    Array(kids).each do |e|
      next unless e.respond_to? :walk
      e.walk(&block)
      called = true
    end
    yield(self) unless called
  end

  def show
    walk { |x| puts "show #{x.kids}" }
  end
end

t = Node.new([Node.new("a"), Node.new([Node.new("b")])])

t.walk { |x| p x.kids }
p t.walk.to_a.size

seen = []
t.walk { |x| seen << x.kids }
p seen

count = 0
t.walk { |x| count += 1 }
p count

t.walk { |x| next if x.kids == "a"; p x.kids }
t.walk(&:kids)
t.walk { |x| p x.kids } if count == 2
t.show

def first_leaf(t)
  t.walk { |x| return x.kids }
  :none
end
p first_leaf(t)

t.walk { |x| p x.kids; break }

begin
  t.walk { |x| raise "stopped at #{x.kids}" }
rescue => e
  p e.message
end
