# super to the binding's dup, which runs no copy hook
require "stringio"

class Own < StringIO
  def initialize_copy(other) = super
  def dup = super
end
p Own.new(+"abc").dup.class
