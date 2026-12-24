# spinel: reject-define-method-name
# The macro's hook calls a method of another module, which appends to the
# Array the class's instance variable holds: Ruby defines body_2, so the
# macro is not expanded with the Array the class body made.
module Registry
  def self.add(k, n) = k.list << n
end

module Macros
  def attribute(name)
    declare(name)
    define_method("#{name}_#{list.size}") { name.to_s }
  end
end

class Base
  extend Macros
  @list = [:id]
  def self.list = @list
  def self.declare(n)
    Registry.add(self, n) if n == :body
    nil
  end
  attribute :title
  attribute :body
end

p Base.instance_methods(false).sort
