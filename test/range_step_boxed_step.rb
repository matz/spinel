# An Integer Range stepped by a step held in a value of more than one
# kind: a Float there walks CRuby's Float sequence, an Integer the Integer
# one, and a zero or a non-number raises as CRuby does.

s = [0.5, "x"][0]
p (-1..1).step(s).to_a
(-1..1).step(s) { |x| p x }
p (-1...1).step(s).to_a
p (0..2).step([0.75, "x"][0]).to_a

i = [2, "x"][0]
p (1..7).step(i).to_a
r = []
(1...7).step(i) { |x| r << x }
p r

def pick(v) = v
pick("x") if ARGV.size > 99
p (1..2).step(pick(0.25)).to_a
p (1..9).step(pick(4)).to_a

z = [0, "x"][0]
p((((1..3).step(z).to_a) rescue $!))
p((((1..3).step([0.0, "x"][0]) { |x| p x }) rescue $!))
p((((1..3).step(["y", 1][0]).to_a) rescue $!))
p((((1..3).step([:k, 1][0]) { }) rescue $!))
p((((1..3).step([nil, 1][0]).to_a) rescue $!))

t = 0.0
(0..1).step([0.25, :a][0]) { |x| t += x }
p t
