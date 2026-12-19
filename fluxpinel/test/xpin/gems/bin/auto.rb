# A program with a gem that loads its files by an autoload of a path of
# the run (autogem). With `xpin compile --select`, the interpreter runs
# the autoload and the reads of its constants, and spinel compiles the
# rest.
require "autogem"

puts Autogem.greet(ARGV.first)
puts Autogem.leave
puts Autogem.mark
