failing = true
groups = [1, 2, 3].slice_when do |left, right|
  raise "predicate failed" if failing && left == 2
  true
end
p groups.next
begin
  groups.next
rescue RuntimeError => error
  p error.message
end
failing = false
p groups.peek
p groups.next
p groups.next
p groups.next
2.times do
  begin
    groups.next
  rescue StopIteration => error
    p error.result
  end
end
