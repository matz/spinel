# A program with a gem that has a public method that spinel refuses and
# that the program does not call (tablegem). `xpin compile --select` has
# no choice for it, and tells the classes for --ext-class. With that
# option, spinel compiles the program.
require "tablegem"

puts Tablegem.greet(ARGV.first)
puts Tablegem.rule
