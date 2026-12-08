# spinel: reject-define-method-name
# The String the helper's residual reads is the caller's local too
# (`fk`), which the caller then hands on again: a fresh literal of its
# bytes would be another object (Ruby prints `true` for equal?), so the
# parameter is not written afresh and the helper's define_method is
# refused.
class Registry
  def self.cols = (@cols ||= [])
  def self.add(c) = cols << c
end
module Macros
  def record(col, as)
    Registry.add(col)
    define_method(as) { 1 }
  end
  def belongs_to(name)
    fk = "#{name}_id"
    record fk, name
    Registry.add(fk)
  end
end
class Comment
  extend Macros
  belongs_to :todo
end
p Comment.instance_methods(false), Registry.cols, Registry.cols[0].equal?(Registry.cols[1])
