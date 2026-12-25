# A super in initialize_copy or initialize runs the superclass's only once it
# is defined, and what is behind it before that and after a remove_method.
class Base
  def initialize = @list = [1]
  attr_reader :list
end
class Copied < Base
  def initialize_copy(orig)
    super
    @list = @list.dup
    puts "Copied copy"
  end
end
def copies(o)
  a = o.dup
  a.list << 2
  b = o.clone
  b.list << 3
  p o.list, a.list, b.list
end

orig = Copied.new
copies(orig)
class Base
  def initialize_copy(orig) = puts("Base copy")
end
copies(orig)
class Base
  remove_method :initialize_copy
end
copies(orig)

# two levels up
class Far; end
class Near < Far; end
class Leaf < Near
  def initialize_copy(orig) = (super; puts "Leaf copy")
end
leaf = Leaf.new
leaf.dup
class Far
  def initialize_copy(orig) = puts("Far copy")
end
leaf.dup
class Near
  def initialize_copy(orig) = (super; puts "Near copy")
end
leaf.dup

class Later; end
class Built < Later
  attr_reader :n
  def initialize(n)
    super()
    @n = n
  end
end
p Built.new(1).n
class Later
  def initialize = puts("Later")
end
p Built.new(2).n

# an ivar only the later one sets is nil before it
class Unset; end
class Reads < Unset
  attr_reader :v, :a, :f
  def initialize(v) = (super(); @v = v)
end
def reads = Reads.new(3)
p reads.a, reads.f, reads.a.nil?
class Unset
  def initialize = (@a = 4; @f = 1.5)
end
p reads.a, reads.f, reads.a.nil?

# a module's initialize between two of classes'
class Top; end
class Mid < Top; end
class Low < Mid
  def initialize(v) = (super(); puts "Low")
end
class Other
  def initialize(v) = puts("Other")
end
def build(k) = k.new(1)
build(Other)
module Mixed
  def initialize(*) = puts("Mixed")
end
class Top
  include Mixed
end
build(Low)
class Mid
  def initialize = puts("Mid")
end
build(Low)

# the subclass's defined again after the superclass's: the object the first one made still reads nil
class Kept; attr_reader :v; end
class Twice < Kept
  def initialize = super
end
early = Twice.new
class Kept
  def initialize = @v = 7
end
class Twice
  def initialize = super
end
p early.v, early.v.nil?, Twice.new.v
