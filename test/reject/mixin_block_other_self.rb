# spinel: reject-unsupported: include or prepend in a block given to a method of the class whose use of the block the compiler cannot follow
# An include in a block that a class method runs with another class as
# self: the module belongs to that class
module Greet
  def greet = :greet
end

class Other
end

class Exec
  def self.run(&blk) = Other.instance_exec(&blk)
  run { include Greet }
end
p Other.new.greet
