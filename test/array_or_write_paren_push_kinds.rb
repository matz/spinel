# The elements a push through `(x ||= [])` stores decide the Array's kind,
# for an instance variable and for a local, as they do for `x ||= []`
# followed by `x << v`.
class Bag
  def add(v)
    (@items ||= []) << v
    self
  end

  def add_pair(k, v)
    (@pairs ||= []) << [k, v]
    (@flat ||= []).push(k, v)
    (@head ||= []).unshift(v)
    self
  end

  def items = @items
  def all = [@pairs, @flat, @head]
end

b = Bag.new
b.add(1).add("s").add(:t).add(nil).add([2])
p b.items
p Bag.new.add(1.5).add(2.5).items.sum
p Bag.new.add_pair(:a, 1).add_pair(:b, "two").all

class Seeded
  def initialize
    @x = [1]
  end

  def add(v)
    (@x ||= []) << v
    self
  end

  def x = @x
end
p Seeded.new.add("s").x

def doubled(vs)
  out = nil
  vs.each { |v| (out ||= []) << v * 2 }
  out
end
p doubled([1, 2, 3]), doubled([])

def floats(c)
  (a ||= []) << 1.5
  a << 2 if c
  a
end
p floats(true), floats(false)

def chain
  (a ||= []) << "x" << "y"
  a
end
p chain

def text
  (s ||= +"a") << "b"
  s
end
p text

def shifted
  (n ||= 1) << 3
end
p shifted
