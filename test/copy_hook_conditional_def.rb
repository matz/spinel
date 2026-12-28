# An initialize_dup or initialize_clone defined under a run-time condition, or
# removed before one, is run by dup and clone as the versions then stand.
class Doc
  attr_reader :list
  def initialize = @list = [1]
  unless ENV["COPY_HOOK_CONDITIONAL_DEF"]
    def initialize_clone(o, freeze: nil) = (super; @list = o.list.dup)
    def initialize_dup(o, *rest) = (super(o); @list = o.list.dup)
  end
end
doc = Doc.new
doc.clone.list << 2
doc.dup.list << 3
p doc.list, doc.clone(freeze: true).frozen?

# the subclass's own is removed, the superclass's made under a condition
class Up; end
class Down < Up
  def initialize_dup(o) = (super; puts "Down dup")
  def initialize_clone(o, freeze: nil) = (super; puts "Down clone #{freeze.inspect}")
  def initialize_copy(o) = puts("Down copy")
end
class Low < Down
  def initialize_dup(o) = (super; puts "Low dup")
end
def copies(all)
  all.each do |x|
    x.dup
    x.clone(freeze: false)
  end
end
all = [Up.new, Down.new, Low.new]
copies(all)
puts "--"
class Down
  remove_method :initialize_dup
  remove_method :initialize_clone
end
copies(all)
Down.new.dup
puts "--"
if ARGV.empty?
  class Up
    def initialize_dup(o) = (super; puts "Up dup")
    def initialize_clone(o, freeze: nil) = (super; puts "Up clone #{freeze.inspect}")
  end
end
copies(all)
Down.new.dup

# a rest parameter: the super's entry and the dup's
class Base; end
class Mid < Base
  def initialize_dup(o, *rest) = (super(o); puts "Mid dup")
end
class Leaf < Mid
  def initialize_dup(o) = (super; puts "Leaf dup")
end
mid = Mid.new
Leaf.new.dup
mid.dup
class Mid; remove_method :initialize_dup; end
mid.dup
Leaf.new.dup
class Base
  def initialize_dup(o) = (super; puts "Base dup")
end
mid.dup
Leaf.new.dup

# a hook defined again: a boxed frozen object's clone is frozen past it
class Twice
  attr_reader :k
  def initialize_clone(o) = (super; @k = 1)
  def initialize_dup(o)
    super
    puts "first #{block_given?}"
    yield 1 if block_given?
  end
end
class Twice
  def initialize_clone(o) = (super; @k = 2)
  def initialize_dup(o)
    super
    puts "second #{block_given?}"
    yield 2 if block_given?
  end
end
[Twice.new, Twice.new.freeze].each do |x|
  y = x.clone
  p y.k, y.frozen?
  x.dup
end
Twice.new.dup

# a subclass of Array, its hook's keyword
class List < Array
  attr_reader :n
  if ARGV.empty?
    def initialize_clone(o, freeze: nil) = (super; @n = 4)
  end
end
list = List.new([1])
p list.clone.n, list.clone, list.dup.n
