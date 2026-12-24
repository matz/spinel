# spinel: reject-define-method-name
# The class's state is written with a core method the program redefines: Ruby
# defines title_b.
class String
  def upcase = "b"
end
module Macros
  def attribute(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end
class Base
  extend Macros
  def self.sfx = @sfx
  p @sfx
  @sfx = "a".upcase
  attribute :title
end
p Base.instance_methods(false).sort
