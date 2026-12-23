# A blockless map or selecting call on an Enumerator value answers an
# Enumerator over its each, as long as it, named by the call.
p [1, 2].each_slice(1).select.size
e = [1, 2, 3].each_slice(2)
x = e.select
p x.size
p x.class
p x.to_a
p x.inspect
s = e.map
p s.next
p s.to_a.size
r = [3, 1, 2].each.sort_by
p r.size
p r.to_a
q = [1, 2, 3, 4].each_slice(2).reject
p q.size
p q.each { |a| a.sum > 3 }
m = [1, 2].each_slice(1).collect
p m.with_index { |a, i| a.first + i }

class Other
  def size
  end
end
