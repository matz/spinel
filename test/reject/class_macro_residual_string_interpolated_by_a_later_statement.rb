# spinel: reject-define-method-name
# `grow(fk)` changes the String, and a statement after it interpolates the
# String, where it would be written as the bytes the macro knew.
module Macros
  def attribute(name)
    define_method(name) { name.to_s }
  end
  def belongs_to(name)
    fk = "#{name}_id"
    grow(fk)
    attribute "#{name}_id"
    note("#{fk}!")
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
