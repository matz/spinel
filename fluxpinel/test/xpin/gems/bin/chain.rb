# A program with a gem whose constant gets its value from a constant of
# an autoload of a path of the run (chaingem).
require "chaingem"

puts Chaingem.greet(ARGV.first)
