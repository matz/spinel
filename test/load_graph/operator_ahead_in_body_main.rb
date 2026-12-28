# A class whose body compares its own instances ahead of its ==, in a file a method loads: those are Object's ==.
def load_it = require_relative("operator_ahead_in_body_defs")
xs = [1, "a", nil]
p xs.include?(xs[ARGV.size]), xs[0] == xs[ARGV.size]
load_it
q = Quiet.new
p q == Quiet.new, q != Quiet.new, [q].include?(Quiet.new), q === 3, Kind.new == 5
