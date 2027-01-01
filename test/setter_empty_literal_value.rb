# spinel: share
# The value of `obj.x = []` or `obj.x = {}` is the container the writer was handed, whatever a hand-written writer
# returns.
class Box
  attr_reader :v
  def v=(v)
    @v = v
    42
  end

  def reset = self.v = []
end

b = Box.new
x = (b.v = {})
p x, x.equal?(b.v)
y = (b.v = [])
y << 1
p y, b.v
p b.reset, (b.v = Array.new), (b.v = Hash.new)
r = b.reset
r << :a
p r, b.v
c = Box.new
c.v = b.v = {}
p c.v.equal?(b.v)
p b.send(:v=, [])

# a parameter that the other call sites give one kind
class Ints
  attr_reader :v
  def v=(v)
    @v = v
    nil
  end
end
class Words
  attr_reader :v
  def v=(v)
    @v = v
    "words"
  end
end
class Table
  attr_reader :v
  def v=(v)
    @v = v
    nil
  end
end
i = Ints.new
i.v = [1]
x = (i.v = [])
x << 2
p x, i.v, x.equal?(i.v)
w = Words.new
w.v = ["a"]
x = (w.v = [])
x << "b"
p x, w.v
t = Table.new
t.v = { 1 => 2 }
x = (t.v = {})
x[3] = 4
p x, t.v

# a writer that keeps something else
class Other
  def v=(v)
    v << 1
    v = [5]
    @v = v
    nil
  end
end
x = (Other.new.v = [])
p x

# a class's own writer, by its name, by self and by a class held in a value
class One
  class << self
    attr_reader :v
    def v=(v)
      @v = v
      1
    end

    def reset = self.v = {}
  end
end
class Two
  class << self
    attr_reader :v
    def v=(v)
      @v = v
      2
    end
  end
end
x = (One.v = [])
x << 1
p x, One.v, One.reset
[One, Two].each do |k|
  x = (k.v = [])
  x << k.name
  p x, k.v
end

# a receiver known only when it runs, whose writers return one kind
class Left
  attr_reader :v
  def v=(v)
    @v = v
    1
  end
end
class Right
  attr_reader :v
  def v=(v)
    @v = v
    2
  end
end
[Left.new, Right.new].each do |o|
  x = (o.v = [])
  x << :z
  p x, o.v
end

[Box.new, nil].each do |o|
  x = (o&.v = {})
  p x
end

# two writers whose parameters are of one kind, picked by the run
class Up
  attr_reader :v
  def v=(v)
    @v = v
    1
  end
end
class Down
  attr_reader :v
  def v=(v)
    @v = v
    2
  end
end
Up.new.v = [1]
Down.new.v = [2]
[Up.new, Down.new].each do |o|
  e = (o.v = [])
  e << 3
  p e, o.v
end

# a class method whose writer returns no container
class Cls
  def self.v=(v)
    @v = v
    42
  end

  def self.go
    x = (self.v = [])
    x
  end
end
p Cls.go

# a class's own writer, by self, with a return that does not fit the value
class Mixed
  def self.v=(v)
    @v = v
    ARGV.empty? ? ["s"] : 0
  end

  def self.go
    x = (self.v = [])
    x
  end
end
Mixed.v = [1]
p Mixed.go

# a bare Array.new or Hash.new for a parameter of one kind
i.v = [1]
[i].each { |o| o.v = Array.new }
p i.v, (i.v = (Array.new)), (w.v = Array.new), (t.v = Hash.new)

# an element of another kind goes into both
i.v = [1]
x = (i.v = [])
x << "s"
p x, i.v
(i.v = []) << 1.5
p i.v
x = (i.v = [2])
x << nil
p x, i.v

# a value that is only tested
class Falsy
  def v=(v)
    false
  end
end
def tested
  (Falsy.new.v = []) || (return :wrong)
  (Falsy.new.v = {}) && (return :ok)
  :wrong
end
p tested

# a writer that takes no parameter of its own for it, or more than one
class Rest
  attr_reader :v
  def v=(*v)
    @v = v
    7
  end
end
class Opt
  attr_reader :v
  def v=(v, w = 3)
    @v = v
    w
  end
end
x = (Rest.new.v = [])
x << 1
p x, (Rest.new.v = {}), (Opt.new.v = {})

# an Array of objects
class Item
end
class Items
  def v=(v)
    v << Item.new
    nil
  end
end
s = Items.new
s.v = [Item.new]
p((s.v = []).length)

# an attribute writer or a hand-written one, picked by the run
class Attr
  attr_accessor :v
end
a = Attr.new
a.v = [1]
d = Down.new
d.v = [2]
[a, d].each do |o|
  x = (o.v = [])
  x << 4
  p x, o.v, x.equal?(o.v)
end

# a class's own writer whose name is not ASCII
class Accent
  def self.é=(v)
    @v = v
    42
  end

  def self.go = self.é = {}
end
x = (Accent.é = [])
x << 1
p x, (Accent.é = [2]), Accent.go

# an object stored through the assigned value alone keeps its class
class Pt
  attr_reader :a

  def initialize(a)
    @a = a
  end
end

class Holder
  attr_reader :opts, :kids

  def opts=(v)
    @opts = v
    nil
  end

  def kids=(v)
    @kids = v
    @dirty = true
  end

  def reset
    self.kids = []
  end
end

h = Holder.new
(h.opts = {})["theme"] = Pt.new(1)
p h.opts["theme"].a
k = (h.kids = [])
k << Pt.new(2)
p h.kids[0].a
h.reset << Pt.new(3)
p h.kids[0].a

class Filled
  attr_reader :all

  def all=(v)
    @all = v
    nil
  end
end
k = (Filled.new.all = [Pt.new(4)])
p k[0].a
