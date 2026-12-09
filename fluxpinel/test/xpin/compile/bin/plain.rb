# A program that spinel compiles: the binary has no interpreter.
require_relative "../lib/greet"

puts Greet.hello(ARGV.first || "world")
