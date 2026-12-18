# spinel: reject-define-method-name
# A module defines !=, another includes it, and Object includes that one:
# String answers != by it, so the residual's String is not checked by the
# guard's `!=`, and the macro's define_method is refused as before.
module NeverDiffers
  def !=(o) = false
end
module Mix
  include NeverDiffers
end
class Object
  include Mix
end
class Registry
  def self.bang(c) = (c << "!")
end
module Macros
  def belongs_to(name)
    fk = "#{name}_id"
    Registry.bang(fk)
    define_method(fk) { 1 }
  end
end
class Comment
  extend Macros
  belongs_to :todo
end
p Comment.instance_methods(false).sort
