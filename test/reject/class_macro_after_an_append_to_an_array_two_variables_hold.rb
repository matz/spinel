# spinel: reject-define-method-name
# A macro gives two instance variables one Array, and the class body appends
# to it through the other: Ruby defines title_2.
module Macros
  def attribute(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end

  def link = @other = @list
end

class Base
  extend Macros
  def self.sfx = @other.size
  @list = [:id]
  link
  @list << :name
  attribute :title
end

p Base.instance_methods(false).sort
