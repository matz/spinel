# String#insert on a boxed String: a negative index counts from the end and
# inserts after that character, and one past the start raises IndexError
# as the typed String's insert does.
ROWS = [["abc", 1], ["日本", 2]]
ROWS.each do |(s, _)|
  [-6, -5, -4, -3, -2, -1, 0, 3, 4].each do |i|
    p((s.dup.insert(i, "X") rescue $!))
  end
end
