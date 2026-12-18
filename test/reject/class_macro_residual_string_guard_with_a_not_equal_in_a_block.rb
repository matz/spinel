# spinel: reject-define-method-name
# A def of != in a block (here a class_eval of String's) may be a method
# of any class the block runs in: the residual's String is not checked by
# the guard's `!=`, and the macro's define_method is refused as before.
class Patch
  String.class_eval do
    def !=(o) = false
  end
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
