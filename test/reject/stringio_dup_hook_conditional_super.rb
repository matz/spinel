# A super the run may not reach: CRuby's copy is uninitialized on that path
require "stringio"

class Own < StringIO
  def initialize_copy(other)
    super if ARGV.size > 0
  end
end
p Own.new(+"abc").dup.read
