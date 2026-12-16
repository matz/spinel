# An ArithmeticSequence index of an Array, and a Range argument of
# Float#clamp, held in a value of more than one type.
s = (1..).step(2)
s = nil if ARGV.size > 99
p(([1, 2, 3, 4, 5][s] rescue $!.message))
s2 = (1.0..).step(2)
s2 = nil if ARGV.size > 99
p(([1, 2, 3, 4, 5][s2] rescue $!.message))
s3 = [(0..).step(2), 1][0]
p(([1, 2, 3, 4, 5][s3] rescue $!.message))
a = [1, 2, 3, 4, 5]
a = nil if ARGV.size > 99
p a[(1..).step(2)]
r = (1.0..)
r = nil if ARGV.size > 99
p(([1, 2, 3, 4, 5][r.step(2)] rescue $!.message))
q = 1.0..3.0
q = nil if ARGV.size > 99
p((0.5.clamp(q) rescue $!.message))
q2 = 1..3
q2 = nil if ARGV.size > 99
p((5.0.clamp(q2) rescue $!.message))
p((0.5.clamp([1.0..3.0, 1][0]) rescue $!.message))
q3 = 1.0...3.0
q3 = nil if ARGV.size > 99
p((5.0.clamp(q3) rescue $!.message))
p((2.5.clamp(q) rescue $!.message))
q4 = 1
q4 = 1.0..2.0 if ARGV.size > 99
p((2.5.clamp(q4) rescue $!.message))
q4 = 1
q4 = 1.0..2.0 if ARGV.size > 99
p((2.clamp(q4) rescue $!.message))
p((2.5.clamp(q4) rescue $!.message))
q5 = nil
q5 = 1..2 if ARGV.size > 99
p((2.clamp(q5) rescue $!.message))
q6 = "s"
q6 = 1..2 if ARGV.size > 99
p((2.5.clamp(q6) rescue $!.message))
