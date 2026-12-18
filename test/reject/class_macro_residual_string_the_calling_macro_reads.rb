# spinel: reject-define-method-name
# A macro's `grow(s)` changes the String its caller passed it, which the
# caller names a method by after the macro returns: Ruby defines post_idx.
module Macros
  def inner(s)
    grow(s)
    define_method("#{:with}_key") { 1 }
  end
  def belongs_to(name)
    fk = "#{name}_id"
    inner(fk)
    define_method(fk) { 1 }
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
