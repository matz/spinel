# A residual may change the String (here `replace`), and the macro then
# writes the local again from it (`s = "#{s}_suffix"`): the new String is
# made from bytes the residual may have changed, so it cannot be folded to
# the ones the macro read. Ruby prints "changed_suffix"; the expansion is
# refused as before.
class Registry
  def self.change(c) = c.replace(ARGV.size > 5 ? c : "changed")
end
module Macros
  def belongs_to(name)
    s = "#{name}_id"
    Registry.change(s)
    s = "#{s}_suffix"
    define_method(:fixed) { s }
  end
end
class Comment
  extend Macros
  belongs_to :todo
end
p Comment.new.fixed
