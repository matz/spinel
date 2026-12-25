# A receiverless class_variables in a singleton method or an extended
# module's method lists as self's does.
class A
  @@a = 1
  class << self
    def one = class_variables
    def two = self.class_variables
  end

  def self.three = class_variables.size
end
p A.one, A.two, A.three

module H
  def held = class_variables
end
class B
  @@b = 2
  extend H
end
p B.held
