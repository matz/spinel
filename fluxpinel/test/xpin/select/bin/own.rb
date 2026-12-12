# A line with two calls of `load` with no receiver: the one in Own#run is
# the method of Own, which spinel compiles, and the one at the top level is
# the load of Kernel, which spinel refuses. spinel names the line and no
# column, so `xpin compile --select` rewrites no call of the line: the
# interpreter runs all of this program.
require_relative "../lib/counter"

class Own
  def load(name) = puts("own #{name}")
end

class Own; def run = load("first"); end; Own.new.run; p load(ARGV.fetch(0))
p Counter.made
