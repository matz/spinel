# A sum or a cycle handed a held block that is nil is the call without one:
# sum adds the elements, cycle answers its Enumerator.
def sum_of(o, b) = o.sum(&b)
p sum_of([3, 1, 2], nil), sum_of(1..3, nil), sum_of([0.5, 1], nil)
p sum_of([3, 1, 2], proc { |x| x * 2 })

def sum_kept(o, &b)
  t = b
  o.sum(&t)
end
p sum_kept([3, 1, 2]), sum_kept(1..3), sum_kept([1]) { |x| x * 5 }

class Held
  def initialize(&b) = @b = b
  def total(o) = o.sum(&@b)
  def around(o, n) = o.cycle(n, &@b)
end
p Held.new.total([4, 5]), Held.new.total(1..4), Held.new { |x| -x }.total([4, 5])

begin
  sum_of(["a", "b"], nil)
rescue TypeError => e
  puts e.message
end

def spin(r, b) = r.cycle(2, &b)
e = spin(1..3, nil)
p e, e.size, e.next, e.to_a, e.map { |x| x + 1 }
p spin(1..2, proc { |x| p x })

def turn(o, n, b) = o.cycle(n, &b)
p turn(1..3, 3, nil).to_a, turn([1, 2], 2, nil).to_a, turn({ a: 1 }, 2, nil).to_a
turn([7], 2, proc { |x| p x })
turn(1..2, 1, proc { |x| p x })

p Held.new.around(1..2, 2).to_a, Held.new.around([5], 3).to_a
Held.new { |x| p x }.around(1..2, 2)
