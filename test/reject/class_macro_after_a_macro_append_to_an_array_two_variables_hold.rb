# spinel: reject-define-method-name
# A macro gives two instance variables one Array, and another appends to it
# through one of them: Ruby defines title_2.
module Macros
  def attribute(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end

  def link = @other = @list
  def add(x) = @list << x
end

class Base
  extend Macros
  def self.sfx = @other.size
  @list = [:id]
  p @list.size
  link
  add :name
  attribute :title
end

p Base.instance_methods(false).sort
