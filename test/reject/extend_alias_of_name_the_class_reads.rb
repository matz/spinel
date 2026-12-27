# The class has `copied` as a singleton reader, ahead of the module's alias:
# the alias is not bound over it.
module Copies
  def orig = "module"
  alias copied orig
end

class Holder
  class << self
    attr_reader :copied
  end

  def self.orig = "own"

  extend Copies
end

p Holder.copied
