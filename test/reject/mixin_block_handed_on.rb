# spinel: reject-unsupported: include or prepend in a block given to a method of the class whose use of the block the compiler cannot follow
# An include in a block that a class method hands on to another method:
# the block may run during the call, and the class would lack the module
module Greet
  def greet = :greet
end

class Handed
  def self.wrap = yield
  def self.run(&blk) = wrap(&blk)
  run { include Greet }
end
p Handed.new.greet
