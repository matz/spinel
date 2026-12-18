# spinel: reject-unsupported: extend in a block given to a method of the class
# An extend in a block that a class method of the class runs: the class
# would lack the module's methods
module Greet
  def greet = :greet
end

class Extended
  def self.run = yield
  run { extend Greet }
end
p Extended.greet
