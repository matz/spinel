# A program with two gems of RubyGems, and a place that spinel refuses in
# one of them (the load of loadgem). With `xpin compile --select`, the
# interpreter runs the file of plugins/, and spinel compiles the rest: the
# files of the gems too.
require "plaingem"
require "loadgem"

p Loadgem.run(File.join(__dir__, "../plugins/twice.rb"))
puts Plaingem.twice(ARGV.first.to_i)
