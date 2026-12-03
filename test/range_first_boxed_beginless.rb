# Range#first on a beginless Range held in a value of more than one kind
# raises CRuby's RangeError, as the Range written in place does; a Range
# with a begin answers it.

q = [(..1), 1][0]
p((q.first rescue $!))
p((q.first(1) rescue $!))
p((q.min rescue $!))

r = (..5)
r = nil if ARGV.size > 99
p((r.first rescue $!))

p((([(...1.5), 1][0]).first rescue $!))
p((([(.."b"), 1][0]).first rescue $!))

p ([(3..1), 1][0]).first
p ([(2..), 1][0]).first
p ([(1.5..2.5), 1][0]).first
p ([("a".."c"), 1][0]).first
p ([(4..9), 1][0]).first(2)

p((([("a"..), 1][0]).last rescue $!))
p((([(1..), 1][0]).last rescue $!))
p ([("a".."c"), 1][0]).last
p ([(1...4), 1][0]).last
