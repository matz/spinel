# A class method named include, prepend or extend that the class itself or a
# superclass defines answers a bare call in its class methods.
class Base
  def self.include(x) = [:own_include, x]
  def self.prepend(x) = [:own_prepend, x]
  def self.mix(x) = include(x)
end

class Below < Base
  def self.both(x) = [include(x), prepend(x)]

  class << self
    def again(x) = include(x)
  end
end

class Other
  def include(x) = x
end

p Base.mix(3), Below.mix(4), Below.both(5), Below.again(6)
p Other.new.include(7)
