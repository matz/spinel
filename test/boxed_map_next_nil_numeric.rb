# map over a value known only at run time (an Array that may be nil),
# whose block answers a number or nil through `next`: the nil is kept,
# where the Integer slot made it 0 or raised TypeError.
a = ["1", "z"]
a = nil if ARGV.size > 99
p(a.map { |s| Integer(s) rescue next })
p(a.map { |s| next if s == "z"; Integer(s) })
p(a.map { |s| next if s == "1"; s.size })
p(a.map { |s| next 2.5 if s == "z"; 1.5 })
p(a.map { |s| next nil if s == "z"; 0.5 })
