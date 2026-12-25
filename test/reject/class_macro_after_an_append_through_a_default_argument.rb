# spinel: reject-define-method-name
# A reader hands the class's Array on through its default argument, and the class
# body appends to it: Ruby defines title_2.
module Macros
  def attribute(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class Base
  extend Macros
  def self.sfx = @list.size
  def self.list(value = @list) = value
  p @list
  @list = [:id]
  list << :name
  attribute :title
end
p Base.instance_methods(false).sort
