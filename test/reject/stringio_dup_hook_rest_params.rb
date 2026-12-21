# A copy hook that takes a rest parameter
require "stringio"

class Own < StringIO
  def initialize_copy(*) = super
end
p Own.new(+"abc").dup.read
