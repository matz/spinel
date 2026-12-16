# super in a class method of a module that a class and its superclass
# both extend: the module is on the path once, as in CRuby.

module Named
  def inherited(base)
    super
    puts "Named #{base}"
  end
end
module Valid
  def inherited(base)
    puts "Valid #{base}"
    super
  end
end
class Base
  extend Named
  extend Valid
end
class Sub < Base; end
class Mid < Base
  extend Named
  extend Valid
end
class Leaf < Mid; end

# a class method above the modules, and one in the subclass
module Tag
  def tag = "Tag " + super
end
class Root
  def self.tag = "Root"
  extend Tag
end
class Kid < Root
  extend Tag
  def self.tag = "Kid " + super
end
p Root.tag, Kid.tag

# the module comes in through another module in the subclass
module Wrap
  include Tag
  def tag = "Wrap " + super
end
class Other < Root
  extend Wrap
end
p Other.tag

# one class extends a module twice, with another module between
class Twice
  extend Named
  extend Valid
  extend Named
end
class TwiceKid < Twice; end

# the module comes in again through a module that includes it
module Trans
  include Named
end
class Model
  extend Named
  extend Valid
  extend Trans
end
class ModelKid < Model; end
