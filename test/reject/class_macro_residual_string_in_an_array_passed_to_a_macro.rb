# spinel: reject-define-method-name
# `grow(fk)` changes the String an Array holds, and a macro called after it
# takes the name of its method from the Array: Ruby defines post_idx.
module Macros
  def attribute(name)
    define_method(name) { name.to_s }
  end
  def belongs_to(name)
    fk = "#{name}_id"
    box = [fk]
    grow(fk)
    attribute box[0]
  end
end
class Base
  extend Macros
  def self.grow(k) = k << "x"
  def self.note(k) = (@log ||= []) << k
end
class Comment < Base
  belongs_to :post
end
p Comment.instance_methods(false)
