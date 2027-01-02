# An Array parameter kept in an instance variable beside an alternative is the caller's own Array.
class OrEmpty
  attr_reader :items
  def initialize(items = nil) = @items = items || []
  def add(x) = @items << x
end
a = [1, 2]
o = OrEmpty.new(a)
o.items << "y"
o.add(:z)
p o.items, a, o.items.equal?(a)
o = OrEmpty.new
o.add("s")
p o.items, OrEmpty.new.items

class OrAssigned
  attr_reader :items, :more
  def initialize(items = nil, more: nil)
    items ||= []
    @items = items
    @more = more.nil? ? [0] : more
  end
end
a = [1]
b = [2.5]
o = OrAssigned.new(a, more: b)
o.items << "y"
o.more << nil
p a, b, OrAssigned.new.items, OrAssigned.new.more

# through calls that answer the Array itself
class Kept
  attr_reader :m, :n, :o
  def initialize(m, n, o)
    @m = m.to_a
    @n = Array(n)
    o = [] if o.nil?
    @o = o.itself
  end
end
a, b, c = [1], [2], [3]
k = Kept.new(a, b, c)
k.m << "m"
k.n << :n
k.o << 1.5
p a, b, c

# a copy is not the caller's
class Copy
  attr_reader :items
  def initialize(items = nil) = @items = (items || []).dup
end
a = [1]
d = Copy.new(a)
d.items << "y"
p d.items, a

# Integers alone stay as they are
class Plain
  attr_reader :items
  def initialize(items = nil) = @items = items || []
end
a = [1]
l = Plain.new(a)
l.items << 2
p a, a.sum, Plain.new.items
