# A require of a computed path in a method, and a send of a name made at
# run time before the program's own require: the send may call the method,
# whose require may load a file of date first, so date's files have no
# fixed place and the alias in DateTime's singleton class is refused.
def go(path) = require(path)
x = gets.to_s.chomp
send(x) unless x.empty?
require "date"
p Date.new(2001, 2, 3).to_s
