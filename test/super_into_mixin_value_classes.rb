# A class method that calls super into an extended module's method, called on
# a subclass: self is the subclass there, and the value super answers is one
# of it. The module's copy behind the class's own method was missing from
# the classes super's value may have (NoMethodError), and a subclass that
# extends the module again, which changes nothing, ran it for the parent.
module Creates
  def create = new
  def label = name
end
class Base
  extend Creates
  def self.create = super
  def self.label = "<" + super + ">"
  def hi = "base"
end
class Again < Base
  extend Creates
  def hi = "again"
  def only_again = "only again"
end
class Plain < Base
  def hi = "plain"
  def only_plain = "only plain"
end
puts Base.create.hi, Base.label
puts Again.create.hi, Again.label
puts Plain.create.hi, Plain.label
puts Again.create.only_again
puts Plain.create.only_plain

# two modules, one extended again below, one extended under a condition
module Creates2
  def create = new
end
module Wraps
  def create = super
end
class Base2
  extend Creates2
  extend Wraps
  def self.create = super
end
class Plain2 < Base2
  def only_plain = "only plain"
end
class Again2 < Base2
  extend Wraps
  extend Creates2
  def self.create
    r = super
    r
  end
  def only_again = "only again"
end
puts Plain2.create.only_plain, Again2.create.only_again
COND = ARGV.empty?
module Late
  def create = super
end
class Cond < Base2
  extend Late if COND
  def self.create = super
  def only_cond = "only cond"
end
puts Cond.create.only_cond
class Ins
  def shout = "ins"
end
module Mk
  def make(x) = x
end
class U
  include Mk
  def make(x) = super
end
module Pre
  def build(x) = super
end
class P
  prepend Pre
  def build(x) = [x].first
end
puts U.new.make(Ins.new).shout, P.new.build(Ins.new).shout

# the instance side: an included method's value through super
module Loud
  def make = Special.new
end
class Special
  def shout = "special"
end
class Other
  def shout2 = "x"
end
class Base3
  include Loud
  def make = super
end
module Pre3
  def build = super
end
class P3
  prepend Pre3
  def build = Special.new
end
x = Base3.new.make
puts [x, 1].first.shout
y = P3.new.build
puts [y, 2].first.shout

# the class a default of the mixin's method makes, where the super hands on a
# splat
module Fills
  def fills(a, b = Plain2.new, k: 1) = b.only_plain2
end
class Plain2; def only_plain2 = "made by a default"; end
class Hands
  include Fills
  def fills(*a) = super
end
p Hands.new.fills(1)
