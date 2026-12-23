# spinel: not-cruby: CRuby makes the alias, where Spinel raises NotImplementedError
# An alias_method whose new name is known only at run time makes no alias. Where the class itself defines a
# method of that name, the method raises NotImplementedError when called, where it would keep running.
def check
  yield
  puts "no error"
rescue NotImplementedError => e
  puts e.message.split(": ", 2).first
end

class A
  attr_reader :r
  attr_accessor :a
  def initialize = (@r = @a = 1)
  def o = :old
  def m = :mm
  def later = :no
  define_method(:dm) { :dm }
  def self.cm = :cm

  nm = [:m].first
  alias_method nm, :o
  nm = ["r"].first
  alias_method nm, :o
  nm = [:a=].first
  public alias_method(nm, :o)
  alias_method(*[[:dm].first, :o])
  alias_method "#{[:lat].first}er", :o
  class << self
    nm = [:cm].first
    alias_method nm, :name
  end

  def run = m
end
x = A.new
check { x.m }
check { x.run }
check { x.send([:m].first) }
check { x.public_send([:r].first) }
check { x.r }
check { x.instance_eval { later } }
check { x.a = 2 }
p x.a, x.o, A.new.respond_to?(:m)
check { x.dm }
check { A.cm }

# a definition that runs later takes the name back
class A
  def m = :again
end
check { p x.m }
check { x.later }

# an alias that changes nothing leaves the method
class B
  def bm = :mm
  alias bn bm
  nm = [:bm].first
  alias_method nm, :bm
  alias_method nm, :bn
end
check { p B.new.bm }

# a name another alias or a Method object reaches is left as it was
class C
  def o = :o
  def w = :w
  alias ww w
  nm = [:w].first
  alias_method nm, :o
end
check { p C.new.ww }

# a declaration behind a visibility word, or spelled `attr`
class Worded
  def initialize = @pm = @qm = @am = :iv
  def o = :old
  public attr_reader :pm
  private attr_accessor :qm
  attr :am
  public define_method(:dm) { :dm }
  private_class_method def self.cm = :cm
  def self.call_cm = cm
  def call_qm = qm
  nm = [:pm].first
  alias_method nm, :o
  nm = [:qm].first
  alias_method nm, :o
  nm = [:am].first
  alias_method nm, :o
  nm = [:dm].first
  alias_method nm, :o
  class << self
    def o = :o
    nm = [:cm].first
    alias_method nm, :o
  end
end
w = Worded.new
check { w.pm }
check { w.call_qm }
check { w.am }
check { w.dm }
check { Worded.call_cm }
p w.respond_to?(:qm)

# a header written as a path names the same class
module Outer
  class Inner
    def o = :o
    def m = :m
  end
end
class Outer::Inner
  nm = [:m].first
  alias_method nm, :o
end
check { Outer::Inner.new.m }

class Rooted
  def m = :m
end
module Away
  class ::Rooted
    def o = :o
    nm = [:m].first
    alias_method nm, :o
  end
end
check { Rooted.new.m }

# names and splats mixed are one list of arguments
class Mixed
  def o = :o
  def a = :a
  def b = :b
  def c = :c
  x = [:a].first
  alias_method(*[], *[x, :o])
  x = [:b].first
  alias_method(*[x], :o)
  x = [:c].first
  alias_method(x, :o, *[])
end
check { Mixed.new.a }
check { Mixed.new.b }
check { Mixed.new.c }

# ...so a name with a definition under a condition gets no guard, though CRuby makes the alias here
class Unsure
  def self.o = :oa
  def self.m = 3
  class << self
    alias_method [:m].first, :o
  end
  def self.m = 29 if [1].first == 2
end
check { p Unsure.m }

# a constant is a name the run tells; a splat of literals is left as written
class Splatted
  def o = :old
  def target = :target
  alias_method(*[:target, :o])
end
check { Splatted.new.target }

class Named
  NEW = :m
  def o = :old
  def m = :m
  alias_method NEW, :o
end
check { Named.new.m }
