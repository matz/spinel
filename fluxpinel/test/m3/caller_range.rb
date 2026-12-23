# Kernel#caller and Kernel#caller_locations with a Range of levels
def lines(a) = a&.map { |l| l.to_s[/\d+:in .*/] }

def inner
  all = caller(0).drop(1)
  p lines(caller(0..0)), lines(caller(1..1)), lines(caller(1..2)), lines(caller(1...2))
  p caller(1..) == all, caller(2..) == all[1..], caller(1..-1) == all, caller(1..-2) == all[..-2]
  p caller(..1).size, caller(-1..) == all[-1..], caller(1..99) == all, caller(1.5..2.5) == all[..1]
  p caller(all.size + 1..), caller(all.size + 2..), caller(-99..1)
  p caller(2..1), caller_locations(2..1)
  p lines(caller_locations(1..1)), caller_locations(1..1).first.lineno
  p caller_locations(1..2).first.class, caller_locations(all.size + 2..)
  p Kernel.caller(1..1) == caller(1..1)
  first, last = 1, 2
  p caller(first..last) == all[0..1]
end
def outer = inner
outer
[1].each { inner }

[[0..1, 1], [nil], ["1"]].each do |args|
  caller(*args)
rescue TypeError => e
  p e.message
end
