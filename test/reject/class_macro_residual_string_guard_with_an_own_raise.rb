# spinel: reject-define-method-name
# The class defines its own `raise`, which a check the expansion would
# write in the class body (`raise NotImplementedError, ... if fk != ...`)
# would call instead of Kernel's: the residual's String is not checked
# that way, and the macro's define_method is refused as before.
class Registry
  def self.cols = (@cols ||= [])
  def self.add(c) = cols << c
  def self.bang(c) = (c << "!")
  def self.swap(c) = c.replace("zz_id")
end
module Macros
  def belongs_to(name)
    fk = "#{name}_id"
    Registry.bang(fk)
    define_method(fk) { 1 }
  end
end
class Comment
  def self.raise(*a) = nil
  extend Macros
  belongs_to :todo
end
p Comment.instance_methods(false).sort
