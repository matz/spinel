# a require in a method whose path is a literal in one arm and a parameter in another, methods of one name that call
# each other, and one that calls itself with a longer path
module Arms
  def self.load_it(quick, name)
    other = quick
    require_relative(other ? "wrapper_part_g" : name)
  end
end
module Base
  def self.fetch(name) = require_relative(name)
end
module M1; def self.fetch(name) = Base.fetch(name); end
module M2; def self.fetch(name) = M1.fetch(name); end
module M3; def self.fetch(name) = M2.fetch(name); end
module M4; def self.fetch(name) = M3.fetch(name); end
module M5; def self.fetch(name) = M4.fetch(name); end
module M6; def self.fetch(name) = M5.fetch(name); end
module M7; def self.fetch(name) = M6.fetch(name); end
module M8; def self.fetch(name) = M7.fetch(name); end
module Longer
  def self.grow(name, left)
    return require_relative(name) if left == 0
    grow(name + "_h", 0)
  end
end
p Arms.load_it(false, "wrapper_part_i"), WrapPartI.hi
p Arms.load_it(true, "wrapper_part_i"), WrapPartG.hi
p M8.fetch("wrapper_part_a"), WrapPartA.hi
p Longer.grow("wrapper_part", 1), WrapPartH.hi
