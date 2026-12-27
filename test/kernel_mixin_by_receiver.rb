# Kernel.prepend and Kernel.include give every object the module's methods
module Shout
  def shout = "#{self}!"
end

module Quiet
  def quiet = "#{self}..."
  def ==(o) = :same
end

class Point
  def to_s = "point"
end

Kernel.prepend Shout
Kernel.include Quiet

p 3.shout, "a".shout, nil.shout, Point.new.shout
p 3.quiet, :b.quiet, Point.new.quiet
p Point.new.respond_to?(:quiet), Point.new.is_a?(Shout)
p 3 == 3, "a" == "b"

module First
  def pick = :first
end

module Second
  def pick = :second
end

module Kernel
  include First
  include Second
  include First
end
p 3.pick, nil.pick
