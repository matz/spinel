# spinel: defer-refusals
# An Integer label met twice in a statement `case` (`when 1 ... when 1`):
# the first arm matches, as in Ruby. A C switch would carry the label twice,
# which C rejects; the statement takes the if-else form. A tail case that a
# refused arm makes a statement (the deferral's finer try) does the same.
def stmt(n)
  case n
  when 1 then puts "first"
  when 2, 1 then puts "second"
  else puts "other"
  end
  nil
end
def tail(n, code)
  case n
  when 1 then 10
  when 1 then send(code, 1); 20
  else 30
  end
end
stmt([1, 3][ARGV.size]); stmt([2, 1][ARGV.size]); stmt(3)
p tail([1, 2][ARGV.size], "3"), tail([2, 1][ARGV.size], "3")
