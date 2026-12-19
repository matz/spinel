# A require of a computed path in a method, and a send of a name made at
# run time before the program's own require: the send may call the method,
# whose require may load base.rb first, so the two files have no fixed
# order and the alias in Stamp's singleton class, which reads the `full`
# of either, is refused.
def go(path) = require(path)
x = gets.to_s.chomp
send(x) unless x.empty?
require_relative "computed_require_send_before_require_lib/stamp"
p Stamp.short("x")
