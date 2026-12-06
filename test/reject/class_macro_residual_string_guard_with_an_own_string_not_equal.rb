# spinel: reject-define-method-name
# The program defines String#!=, which a check the expansion would write
# (`raise NotImplementedError, ... if fk != "todo_id"`) would call instead
# of the builtin: the residual's String is not checked that way, and the
# macro's define_method is refused as before.
class String
  def !=(o) = false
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
