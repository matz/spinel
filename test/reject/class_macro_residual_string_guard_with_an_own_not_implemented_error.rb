# spinel: reject-define-method-name
# The class's namespace has a NotImplementedError of its own, which the
# class body's lookup would find before the builtin: the residual's String
# is not checked by a raise there, and the macro's define_method is
# refused as before.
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
  class NotImplementedError < StandardError; end
end
begin
  class Comment
    extend Macros
    belongs_to :todo
  end
rescue StandardError => e
  p [:std, e.class]
rescue ScriptError => e
  p [:script, e.class]
end
p Comment.instance_methods(false).sort
