# The interpreter runs this file. The gems are in the native part of the
# binary: the require is done, the method is a compiled one, and the
# constant comes from a file of a gem.
require "plaingem"
puts "twice: #{Plaingem.twice(Loadgem::LIMIT)}"
