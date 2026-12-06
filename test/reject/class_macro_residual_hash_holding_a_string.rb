# spinel: reject-define-method-name
# `grow(h[:k])` is left as written in Todo's body, where it appends to
# the String the Hash holds. fk is the same String, so the name
# define_method reads through fk is the grown one: CRuby prints
# [:a_id_x]. The run read the bytes before the append, so the residual
# can't share h; the name is refused.
module Macros
  def grow(s) = s << "_x"

  def mac(name)
    fk = "#{name}_id"
    h = {k: fk}
    grow(h[:k])
    define_method(fk) { 1 }
  end
end
class Todo
  extend Macros
  mac :a
end
p Todo.instance_methods(false).sort
