# clone with freeze: of a subclass that has a copy hook
require "stringio"

class Own < StringIO
  def initialize_copy(other) = super
end
p Own.new(+"abc").clone(freeze: true).class
