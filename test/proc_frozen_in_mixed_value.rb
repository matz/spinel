# A frozen Proc answers true to frozen? when it is held in a value of
# more than one type, and so does its clone.
pr = Proc.new { }
pr.freeze
p pr.frozen?, [pr, 1][0].frozen?, [pr.clone, 1][0].frozen?
p [pr.dup, 1][0].frozen?
q = pr
q = nil if ARGV.size > 99
p q.frozen?

# frozen through the mixed value, read through the typed one
pr2 = proc { |x| x }
p pr2.frozen?
m = [pr2, 1][0]
p m.frozen?
m.freeze
p m.frozen?, pr2.frozen?
p pr2.clone.frozen?, pr2.dup.frozen?

l = lambda { }
p [l, "s"][0].frozen?
