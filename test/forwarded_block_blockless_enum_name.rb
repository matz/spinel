# A method's own `&b` forwarded to each_with_index, find_all or each_entry
# (alone or beside a splat), and the method called with no block: the call
# answers the Enumerator CRuby makes, named as the call was written.

def ewi(t, *a, &b) = t.each_with_index(*a, &b)
p ewi([3, 1, 2])
p(ewi([3, 1, 2]) { |x, i| x })
def rewi(t, *a, &b) = t.each_with_index(*a, &b)
p rewi(1..4)

def fa(t, *a, &b) = t.find_all(*a, &b)
p fa([3, 1, 2])
p(fa([3, 1, 2]) { |x| x > 1 })

def ee(t, *a, &b) = t.each_entry(*a, &b)
p ee(1..4)
p(ee(1..4) { |x| x })

def ewi1(t, &b) = t.each_with_index(&b)
p ewi1([3, 1, 2])
p ewi1([3, 1, 2]).to_a
def fa1(t, &b) = t.find_all(&b)
p fa1([3, 1, 2])
def ee1(t, &b) = t.each_entry(&b)
p ee1(1..4)
p ee1(1..3).to_a
