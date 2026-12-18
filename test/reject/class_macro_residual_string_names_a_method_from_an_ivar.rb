# spinel: reject-define-method-name
# `grow(fk)` changes the String an instance variable holds too, which the
# macro names a method by after it: Ruby defines post_idx.
module Macros
  def belongs_to(name)
    fk = "#{name}_id"
    @key = fk
    grow(fk)
    define_method(@key) { 1 }
  end
end
class Base
  extend Macros
  def self.grow(k) = k << "x"
end
class Comment < Base
  belongs_to :post
end
p Comment.instance_methods(false)
