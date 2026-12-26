# spinel: int64
# A blockless take_while's walk over a Range ends at its last member, the
# greatest Integer of the word included.
m = 9223372036854775807
p (m - 2..m).take_while.with_index { true }
p (m - 2...m).take_while.with_index { true }
p (m - 1..m).drop_while.with_index { |x, i| i < 1 }
e = (m..m).take_while
p e.next
begin
  e.next
rescue StopIteration
  p :end
end
p (-m - 1..m).take_while.next
