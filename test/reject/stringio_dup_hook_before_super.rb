# What runs before super sees CRuby's copy uninitialized, where here it would
# write the String the original shares
require "stringio"

class Own < StringIO
  def initialize_copy(other)
    write("W")
    super
  end
end
p Own.new(+"abc").dup.read
