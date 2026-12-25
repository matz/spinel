# The module extends itself: the alias in its body is of its instance method,
# which M.copied runs, so it is not bound over the module's own class method.
module Copies
  def self.orig = "own"
  def orig = "instance"
  alias_method :copied, :orig
  extend self
end

p Copies.copied
