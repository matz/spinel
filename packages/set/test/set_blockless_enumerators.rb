# Set's block methods called without a block answer an Enumerator over
# themselves, as CRuby's do: select!, filter!, reject!, map!, collect!,
# delete_if, keep_if and classify.
require "set"
s = Set[1, 2, 3]
p s.select!.class
e = s.select!
p e.each { |x| x.odd? }
p s
t = Set[1, 2, 3, 4]
p t.reject!.each(&:even?), t
u = Set[1, 2]
p u.map!.each { |x| x * 10 }, u
p Set[1, 2, 3].delete_if.each { |x| x == 2 }
p Set[1, 2, 3].keep_if.each { |x| x == 2 }
p Set[1, 2, 3].filter!.class, Set[1].collect!.class
p Set[1, 2, 3].classify.each(&:odd?)
