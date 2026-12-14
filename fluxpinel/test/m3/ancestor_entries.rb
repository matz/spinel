# The ancestors of a class are a list of entries. An include or a prepend
# puts the entries of the module in the list at that time, and an entry
# keeps its place. A module can be there two times, and a super goes on
# from the entry where its method was found.

def show
  p yield
rescue => e
  p [e.class, e.message]
end

# an include or a prepend into a module after a class included the module
module Late; def f = :late; end
module Host; end
class TakesHost; include Host; end
module Host; include Late; end
p TakesHost.ancestors.take(3), TakesHost.new.f
module Front; def g = [:front, *super]; end
module Back; def g = [:back]; end
class TakesBack; include Back; end
module Back; prepend Front; end
p TakesBack.ancestors.take(3), TakesBack.new.g
# and a second prepend, which comes first
module Front2; def g = [:front2, *super]; end
module Back; prepend Front2; end
p TakesBack.ancestors.take(4), TakesBack.new.g

# the superclass includes the module after the subclass: two entries
module Twice; def f = [:twice, *super]; end
class Base; def f = [:base]; end
class Sub < Base; include Twice; def f = [:sub, *super]; end
class Base; include Twice; end
class Root; def f = [:root]; end
p Sub.ancestors.take(4)
class Base2 < Root; end
class Sub2 < Base2; include Twice; end
class Base2; include Twice; end
p Sub2.ancestors.take(5), Sub2.new.f
# the subclass includes the module after the superclass: one entry
class Base3; include Twice; end
class Sub3 < Base3; include Twice; end
p Sub3.ancestors.take(3)

# an include and then a prepend of one module: an entry on each side
module Both; def f = [:both, *super]; end
class Under; def f = [:under]; end
class Over < Under; include Both; prepend Both; def f = [:over, *super]; end
p Over.ancestors.take(4), Over.new.f
# a second include and a second prepend add no entry
class Over; include Both; prepend Both; end
p Over.ancestors.take(4)

# a module that a prepended module and an included module both include
module Shared; def f = [:shared, *super]; end
module Pre; include Shared; end
module Inc; include Shared; end
class Ground; def f = [:ground]; end
class PreFirst < Ground; prepend Pre; include Inc; end
p PreFirst.ancestors.take(5), PreFirst.new.f
class IncFirst < Ground; include Inc; prepend Pre; end
p IncFirst.ancestors.take(5), IncFirst.new.f

# a module that prepends a module that prepends a module
module Deep; def f = [:deep, *super]; end
module Middle; prepend Deep; def f = [:middle, *super]; end
module Outer; prepend Middle; def f = [:outer, *super]; end
class Bottom; def f = [:bottom]; end
class TakesOuter < Bottom; include Outer; end
p TakesOuter.ancestors.take(5), TakesOuter.new.f
class LeadsOuter < Bottom; prepend Outer; def f = [:leads, *super]; end
p LeadsOuter.ancestors.take(5), LeadsOuter.new.f

# the order of the modules of one module stays in the class
module One; end
module Two; end
module Pair; include One; include Two; end
class TakesOne; include One; include Pair; end
p TakesOne.ancestors.take(4)
class TakesList; include One, Two; end
p TakesList.ancestors.take(3)

# a method that changes the ancestors before its super goes on from its
# own entry
class Low; def f = [:low]; end
module Again
  def f
    other = Module.new { include Wrap }
    Mid.include(other)
    [:again, *super]
  end
end
module Wrap; include Again; end
class Mid < Low; include Wrap; end
show { Mid.new.f }
module Selfish
  def f
    High.prepend(Selfish)
    [:selfish, *super]
  end
end
class Floor; def f = [:floor]; end
class High < Floor; include Selfish; def f = [:high, *super]; end
p High.new.f, High.ancestors.take(4), High.new.f

# an alias goes on after the entry of the method, under its first name
module Named; def f = [:named, *super]; end
class Plain; def f = [:plain]; end
class Alias < Plain
  include Named
  alias_method :g, :f
end
p Alias.new.g
# an alias of a method of a prepended module, which a super calls: the
# super in it goes on after the module
module Lead; def f = [:lead, *super]; end
class Led
  def f = [:led]
  prepend Lead
  alias_method :g, :f
end
class Follows < Led; def g = [:follows, *super]; end
p Led.new.g, Follows.new.g
# an alias of a method of an included module, with the module before the
# class of the alias too: the super in it goes on after the included one
module Inner; def f = [:inner, *super]; end
class Core; def f = [:core]; end
class Shell < Core; include Inner; alias_method :g, :f; end
class Wrapped < Shell; prepend Inner; def g = [:wrapped, *super]; end
p Wrapped.ancestors.take(5), Wrapped.new.g
# the same with the alias in a module
module Kept; def f = [:kept, *super]; end
module Keeper; include Kept; alias_method :g, :f; end
class Vault; def f = [:vault]; end
class Opened < Vault; include Keeper; prepend Kept; def g = [:opened, *super]; end
p Opened.ancestors.take(5), Opened.new.g

# a block and a define_method body in a method use the entry of the method
module Blocky
  def f = [1].map { [:blocky, *super()] }.first
end
class Solid; def f = [:solid]; end
class Hollow < Solid; include Blocky; prepend Blocky; def f = [:hollow, *super]; end
p Hollow.new.f

# an object that extends a module two times, and its class after it
module Ext; def h = [:ext, *super]; end
class Holder; def h = [:holder]; end
o = Holder.new
o.extend(Ext)
o.extend(Ext)
p o.singleton_class.ancestors[1, 2], o.h
class Holder; include Ext; end
p o.singleton_class.ancestors[1, 3], o.h, Holder.new.h
p o.singleton_methods.sort, o.is_a?(Ext)
# a singleton class that prepends a module keeps its own methods
module Ahead; def ahead = 1; end
lone = Object.new
def lone.own; end
lone.singleton_class.prepend(Ahead)
p lone.singleton_methods(false), lone.singleton_methods.sort

# an include into a module that is in the ancestors two times: each entry
# takes the module
module Tail; def f = [:tail, *super]; end
module Dual; def f = [:dual, *super]; end
class Stone; def f = [:stone]; end
class Carved < Stone; include Dual; prepend Dual; def f = [:carved, *super]; end
module Dual; include Tail; end
p Carved.ancestors.take(6), Carved.new.f
# the entry in the list of the superclass takes it, and the one of the
# subclass has it after itself then
module Tail2; end
module Dual2; end
class Lower; end
class Upper < Lower; include Dual2; end
class Lower; include Dual2; end
module Dual2; include Tail2; end
p Upper.ancestors.take(5)
# a prepend into such a module
module Head3; end
module Dual3; end
class Takes3; include Dual3; prepend Dual3; end
module Dual3; prepend Head3; end
p Takes3.ancestors.take(5)

# a method after more than 128 ancestors
class Far; def far = :far; end
class Near < Far; end
130.times { Near.include(Module.new) }
p Near.new.far

# a cycle
module Ring; end
show { Ring.include(Ring) }
show { Ring.prepend(Ring) }
module Ring2; include Ring; end
show { Ring.include(Ring2) }

# include?, <= and instance_methods read the same list
p Over.include?(Both), Over <= Both, Sub2.instance_methods(false), Over.instance_method(:f).owner
