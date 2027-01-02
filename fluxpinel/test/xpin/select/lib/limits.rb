# Constants of a file that is not the main file: of a module and of a
# class in the module. The interpreter reads each one. It does not see
# Limits::LATE, which has a path.
module Limits
  MAX = 3
  NAMES = %w[a b]
  NONE = nil

  class Box
    SIZE ||= 2

    def initialize(v) = @v = v
    def v = @v
  end

  FIRST = Box.new(7)
end
Limits::LATE = "late"

# A constant with a loop that has a `const_set`: spinel makes the classes
# of the loop at compile time, and only when nothing takes the Hash
# before the loop. So the call that gives KINDS to the interpreter
# follows the loop.
module Shapes
  class Shape; end
  KINDS = { "Round" => 1, "Flat" => 2 }
  KINDS.each do |name, _sides|
    const_set(name, Class.new(Shape))
  end
end
