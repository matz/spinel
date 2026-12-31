# A chain with each_slice kept in a variable runs nothing yet, and stages after each_slice.
log = []
r = (1..4).lazy.each_slice(2).with_index { |s, i| log << i }
p log
p r.first(1), log
p (1..6).lazy.each_slice(2).each_with_index.to_a
p (1..6).lazy.each_slice(2).each_cons(2).to_a
p (1..6).lazy.each_slice(2).zip([7, 8, 9]).first(2)
p (1..6).lazy.each_slice(2).with_object(1).to_a
