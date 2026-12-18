# spinel: reject-define-method-name
# `grow(s)` changes the String an instance variable holds, which a macro
# called after it reads; the variable is written over later. Ruby defines
# post_idx.
module Macros
  def attribute(name)
    define_method(name) { name.to_s }
  end
  def from_key = attribute(@key)
  def belongs_to(name)
    s = @key
    grow(s)
    from_key
    @key = nil
  end
end
class Base
  extend Macros
  def self.grow(k) = k << "x"
  def self.note(k) = (@log ||= []) << k
end
class Comment < Base
  @key = +"post_id"
  belongs_to :post
end
p Comment.instance_methods(false)
