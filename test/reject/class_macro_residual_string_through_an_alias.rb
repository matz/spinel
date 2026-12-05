# spinel: reject-define-method-name
# `grow(fk)` is left as written in Todo's body, where it appends to the
# String fk holds. g holds the same String, so the name define_method reads
# through g is the grown one: CRuby prints [:a_id_x]. The run read g's bytes
# before the append, so the residual can't share fk; the name is refused.
module Macros
  def grow(s) = s << "_x"

  def mac(name)
    fk = "#{name}_id"
    g = fk
    grow(fk)
    define_method(g) { 1 }
  end
end
class Todo
  extend Macros
  mac :a
end
p Todo.instance_methods(false).sort
