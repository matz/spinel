# A copy hook with no super would leave CRuby's copy uninitialized, where the
# copy made here is complete: refused
require "stringio"

class Own < StringIO
  def initialize_copy(other) = @x = 1
end
p Own.new(+"abc").dup.class
