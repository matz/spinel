# an object's to_proc runs once, as the stage is called
class Double
  def to_proc = (puts "to_proc"; proc { |x| x * 2 })
end
[Double.new, :succ].each do |d|
  h = d
  t = [1, 2].lazy.map(&h)
  puts "built"
  p t.to_a, t.to_a
end

# also held under a name, for a chain forced in place or later
h = [Double.new, 1][0]
l = [1, 2].lazy.map(&h)
puts "held"
p l.to_a, l.first(1)
p [3, 4].lazy.map(&h).first(1)
def run(f) = [5].lazy.map(&f).to_a
p run(h), run(:succ), run(proc { |v| v * 7 })

# handlers are converted from the first stage on, after the source is read, and read once each
class Named
  def initialize(n) = @n = n
  def to_proc
    puts "to_proc #{@n}"
    n = @n
    proc { |x| x + n }
  end
end
class Source
  def initialize = @items = [1, 2]
  def to_proc
    @items = [9]
    proc { |x| x * 2 }
  end
  def make(n)
    puts "make #{n}"
    @items = [9]
    proc { |x| x + n }
  end
  def held
    h = [self, 0][0]
    l = @items.lazy.map(&h)
    p l.to_a
  end
  def forced
    h = [self, 0][0]
    p @items.lazy.map(&h).to_a
  end
  def made
    l = @items.lazy.map(&make(1)).select(&:odd?).map(&make(2))
    p l.to_a
  end
  def rewritten
    @f = proc { |x| x + 1 }
    g = proc { |x| x * 100 }
    p [1, 2].lazy.map { |x| @f = g; x }.map(&@f).to_a
    @f = proc { |x| @f = g; x + 1 }
    p [1, 2].lazy.map(&@f).to_a
  end
  def mixed
    a = [Named.new(10), 0][0]
    @g = proc { |x| x * 2 }
    p @items.lazy.map(&a).map(&@g).map(&a).to_a
    p @items.lazy.map(&@g).map(&a).first
  end
end
Source.new.held
Source.new.forced
Source.new.made
Source.new.rewritten
Source.new.mixed
a = [Named.new(1), 0][0]
b = [Named.new(2), 0][0]
l = [1].lazy.map(&a).map(&b)
p l.to_a
p [1].lazy.map(&a).map(&b).to_a

# a source with an effect comes ahead of the handlers, and a later write of the variable is not seen
class Setter
  def set(f) = @f = f
  def items = (puts "items"; [1, 2])
  def pairs
    return enum_for(:pairs) unless block_given?
    yield 1, 2
    yield 3, 4
  end
  def make(n) = (puts "make"; proc { |x| x + n })
  def go
    a = proc { |x| x + 1 }
    b = proc { |x| x * 100 }
    set(a)
    p items.lazy.map { |x| set(b); x }.map(&@f).to_a
    set(a)
    l = items.lazy.map { |x| set(b); x }.map(&@f)
    p l.to_a
    l = items.lazy.map(&make(3)).select(&:even?)
    p l.first(1)
    set(proc { |x, y| [x, y] })
    p pairs.lazy.map(&@f).to_a
  end
end
Setter.new.go
