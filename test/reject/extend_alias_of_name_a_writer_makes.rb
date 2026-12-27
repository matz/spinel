# The class's `attr_writer :copied` makes `copied=`, which answers ahead of the
# module's alias of that name: the alias is not bound over it.
module Copies
  def orig(v = nil) = "module #{v}"
  alias_method :copied=, :orig
end

class Holder
  class << self
    attr_writer :copied
  end

  def self.orig(v = nil) = "own #{v}"
  def self.peek = @copied

  extend Copies
end

Holder.copied = 1
p Holder.peek
