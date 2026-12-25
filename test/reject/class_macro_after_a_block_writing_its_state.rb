# spinel: reject-define-method-name
# A block of the class body writes the instance variable the macro reads:
# Ruby defines title_b, so the macro is not expanded with the value before.
module Macros
  def attribute(name)
    define_method("#{name}_#{sfx}") { name.to_s }
  end
end

class Base
  extend Macros
  @sfx = "a"
  def self.sfx = @sfx
  [1].each { @sfx = "b" }
  attribute :title
end

p Base.instance_methods(false).sort
