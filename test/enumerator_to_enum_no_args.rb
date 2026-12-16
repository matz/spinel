# Enumerator#to_enum and #enum_for with no arguments: a new Enumerator over
# the receiver's each, with a walk of its own and no size.
e = [1, 2].each
f = e.to_enum
p f.to_a
p f.size
p f.class
p f.inspect
e.next
p f.next
p e.next
p e.enum_for.map { |x| x * 2 }
p [3].each_with_index.to_enum.to_a
[5, 6].each_with_index.enum_for.each { |x, i| p [x, i] }
p f.each { }
g = Enumerator.new { |y| y << 1; y << 2; :done }
p g.to_enum.to_a
p g.enum_for.each { }
p g.to_enum.with_index(1).to_a

class Tree
  def initialize(kids) = @kids = kids
  def each_kid
    return to_enum(:each_kid) unless block_given?
    @kids.each { |k| yield k }
  end
end
t = Tree.new(%w[a b]).each_kid
p t.to_enum.to_a
p t.enum_for.include?("b")
