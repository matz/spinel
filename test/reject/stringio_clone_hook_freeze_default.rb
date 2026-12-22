# A freeze: default that runs code would run it on CRuby's copy before super,
# while it is uninitialized
require "stringio"

class Own < StringIO
  def initialize_clone(other, freeze: (pos rescue 7)) = super(other)
end
p Own.new(+"abc").clone.class
