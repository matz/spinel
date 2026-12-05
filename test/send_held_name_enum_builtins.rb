# A send of a held name reaches the Enumerable methods written in Ruby in the
# builtins: grep with its pattern, with no block and with one, and tally.
def snd(o, m, *a, &b) = o.__send__(m, *a, &b)
p snd([4, 1, 3], :grep, 1..3), snd([4, 1, 1], :tally)
p snd([4, 1, 3], :grep, 1..3) { |x| x * 10 }
