# Constants of a file that is not the main file: of a module, of a class
# in the module, and of a path. The interpreter reads each one.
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
