# dup written in a parent of the class that has the hook
require "stringio"

class Base < StringIO
  def cp = dup
end
class Own < Base
  def initialize_copy(other) = super
end
p Own.new(+"abc").cp.class
