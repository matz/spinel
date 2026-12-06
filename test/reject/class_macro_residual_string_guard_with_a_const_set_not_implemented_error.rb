# spinel: reject-define-method-name
# The class const_sets NotImplementedError of its own, which the class
# body's lookup would find before the builtin: a check the expansion would
# write there (`raise NotImplementedError, ... if fk != ...`) would not
# raise the builtin, so the residual's String is not checked that way, and
# the macro's define_method is refused as before.
class Registry
  def self.cols = (@cols ||= [])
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
  const_set(:NotImplementedError, Class.new(StandardError))
  extend Macros
  belongs_to :todo
end
p Comment.instance_methods(false).sort
