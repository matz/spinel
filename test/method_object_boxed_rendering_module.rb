# ...and with modules of the program's own among the values.
module Tool; end
class Box; end
def pick(i) = [1, Tool, Box, Comparable][i]
1.upto(3) { |i| m = pick(i).method(:to_s); p m, m.call }
