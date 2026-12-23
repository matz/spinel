# spinel: reject-define-method-name
# The class body appends to the Array the macro reads: Ruby defines title_2.
module Macros
  def attribute(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end

class Base
  extend Macros
  @list = [:id]
  def self.sfx = @list.size
  @list << :name
  attribute :title
end

p Base.instance_methods(false).sort
