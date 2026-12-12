# A load with a second argument has no rule of `xpin compile --select`:
# the interpreter runs all of this program.
require_relative "../lib/counter"

p load(ARGV.fetch(0), false)
p Counter.made
