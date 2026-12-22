# A run-time alias_method name goes on where the old method is not what a call would run: the name is defined
# again later, dropped before, the class's own over a module's, the old name itself, or never called.
NAME = [:w].first

class Accessor
  def o = :o
  alias_method [:w].first, :o
  attr_accessor :w
end
a = Accessor.new
a.w = 3
p a.w

class Aliased
  def o = :o
  def q = :q
  alias_method [:w].first, :o
  alias w q
end
p Aliased.new.w

class Named
  def o = :o
  def q = :q
  alias_method [:w].first, :o
  alias_method :w, :q
end
p Named.new.w

class Removed
  def o = :o
  def w = :w
  remove_method :w
  alias_method [:w].first, :o
end
p Removed.new.o

class Undefined
  def o = :o
  def w = :w
  undef_method :w
  alias_method [:w].first, :o
end
p Undefined.new.o

module Mixed
  def o = :o
  alias_method [:w].first, :o
end
class Owner
  include Mixed
  def w = :own
end
p Owner.new.w

class Same
  def w = :w
  alias_method [:w].first, :w
end
p Same.new.w

class Splat
  def o = :o
  alias_method(*[:v].first, :o)
end
p Splat.new.o

class Quiet
  def o = :o
  def inspect = "quiet"
  def method_missing(n, *a) = n == :gone ? :gone : super
  alias_method [:inspect].first, :o
  alias_method [:method_missing].first, :o
end
p Quiet.new.o

class Uncalled
  def o = :o
  def w9 = :w9
  alias_method [:w9].first, :o
end
class Other
  def w9 = :other
end
p Other.new.w9, Uncalled.new.o

# a definition written after the `class << self` that set the name runs later, and takes it back
class Later
  class << self
    def o = :o
    def m = :m
    nm = [:m].first
    alias_method nm, :o
  end
  def self.m = :again
end
p Later.m

# a splat of both names is evaluated once
$splats = 0
class Once
  def o = :o
  def m = :m
  alias_method(*($splats += 1; [["other"].first, :o]))
end
p $splats, Once.new.m

# module_function copied the method to the module before the name was taken
module CopiedBare
  module_function
  def o = :o
  def m = :m
  nm = [:m].first
  alias_method nm, :o
end
p CopiedBare.m

module CopiedByName
  def self.x = :x
  def o = :o
  def n = :n
  module_function :n
  nm = [:n].first
  alias_method nm, :o
end
p CopiedByName.n

# classes of one leaf name under different paths stay apart
module Far
  class Leaf
    def m = :far
  end
end
module Near; end
class Near::Leaf
  def o = :o
  def m = :near
  nm = [:m].first
  alias_method nm, :o
end
p Far::Leaf.new.m

# a name also defined under a condition, or in a block, is left as it stands: the order of the two is not known
class Cond
  def o = :oa
  alias_method [:m].first, :o
  def m = 9
end
p Cond.new.m
class Cond
  if [1].first == 1
    def m = 23
  end
end
p Cond.new.m

class Blocked
  def self.o = :oa
  class << self
    alias_method [:q].first, :o
    [1].each { |i|
      define_method(:m) { 36 }
    }
    attr_reader :m
    unless [1].first == 1
      define_method("m") { 48 }
    end
  end
end
p Blocked.m

# an attribute another class also defines under a condition stays as written
class AttrBase
  def o = :soa
  def m = 3
end
class AttrSub < AttrBase
end
p AttrSub.new.m
class AttrBase
  alias_method [:zz].first, :o
  attr_reader :m
end
class AttrSub
  def m = 55 if [1].first == 2
end

# a `class << self` inside another is the metaclass's
class Meta
  class << self
    def m = :outer
    def o = :o
    class << self
      def o = :inner
      def m = :im
      nm = [:m].first
      alias_method nm, :o
    end
  end
end
p Meta.class

# a define_method behind a visibility word is copied by module_function too
module Wrapped
  module_function
  private define_method(:d) { :d }
  def o = :o
  alias_method [:d].first, :o
end
p Wrapped.d

# an exception's attribute writer that is private stays one
class Guarded < StandardError
  attr_accessor :pin
  private :pin=
  def a = 1
  def b = 2
  nm = ["a"].first
  alias_method(nm, :b)
end
begin
  raise Guarded
rescue Guarded, IOError => e
  begin
    e.pin = 1
  rescue NoMethodError => x
    p x.class
  end
  p e.instance_variable_get(:@pin)
end

# the names of a splat of literals are a literal alias's: the method comes back
class Back
  def back = :back
  alias_method(*%i[kk back])
  nm = ["back"].first
  alias_method(nm, :kk)
end
p Back.new.back

# a literal alias of a name that only a run-time alias_method made
LIST = %i[k2 listed]
class Listed
  def listed = :listed
  def o = :o
  alias_method(*LIST)
  alias_method :j, :k2
end
p Listed.new.o
