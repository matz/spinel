# spinel: reject-define-method-name
# A module that defines != is mixed into String by a constant that names
# it under another name: the guard's `!=` on the String may run it, so the
# residual's String is not checked that way, and the macro's define_method
# is refused as before.
module NeverDiffers
  def !=(o) = false
end
Alias = NeverDiffers
class String
  include Alias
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
