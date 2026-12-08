# A class-body macro passes a String it makes for the call
# (`record "#{name}_id", name`) to a helper whose kept statement
# (`Registry.add(col)`, a residual) reads the parameter. No one else holds
# that String, so the class body's statements write it afresh, as they
# write a String local the macro made, and the helper's define_method
# expands.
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
    record "#{name}_id", name
  end
end
class Comment
  extend Macros
  belongs_to :todo
end
p Comment.instance_methods(false), Registry.cols
