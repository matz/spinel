# spinel: reject-define-method-name
# `grow(fk)` changes the String an Array holds, and an attr_accessor in a
# loop over the Array is named by it, through the parameter of the block:
# Ruby defines post_idx. It compiled, and defined post_id.
module Macros
  def attribute(name)
    define_method(name) { name.to_s }
  end
  def belongs_to(name)
    fk = "#{name}_id"
    box = [fk]
    grow(fk)
    box.each { |z| attr_accessor z }
    define_method(:q) { 1 }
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
