# A `method` the program defines is given the String it is called with, not a Symbol.
class Table
  def self.method(name) = [name, name.class]
end
class Named
  class << self
    def look(name) = [name, name.class]
    alias instance_method look
  end
end
class Proxy < BasicObject
  def method_missing(name, *args) = [name, args]
end

p Table.method("make")
p Named.instance_method("make")
p Proxy.new.method("make")
