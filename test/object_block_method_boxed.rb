# A method with a block that the program defines on Object, called on a
# boxed value: a class with a builtin of the name runs its own, any other
# value the program's.
class Object
  def step(a, &b) = b.call(a)
  def each_slice(n) = yield([self.class, n])
  def fetch(k, &b) = b ? b.call([:own, k]) : :none
  def downto(n, &b) = b.call("d#{n}")
end
class Plain; end
class Mine
  def step(a, &b) = b.call("mine#{a}")
end

vals = ["a", nil, :s, Plain.new, Mine.new, 1.0, 1, 1..5, "a".."c", 1r]
vals.each { |x| x.step(2) { |z| p z } }
vals.first(5).each { |x| p(x.step(2) { |z| [z, z] }) }
p(vals[5].step(2) { |z| z }, vals[6].step(2) { |z| z })

[:q, nil, [3, 4, 5], {a: 1}].each { |x| x.each_slice(2) { |z| p z } }
[:q, 7, [3, 4], {a: 1}].each { |x| p(x.fetch(9) { |z| [z, 1] }) }
[:q, nil, 4].each { |x| x.downto(3) { |z| p z } }

# the block sees and writes the locals around it, and may leave early
sum = 0
[:q, 1, 2.0].each { |x| x.step(3) { |z| sum += z } }
p sum
def first_step(x)
  x.step(4) { |z| return [x, z] }
  :none
end
p first_step([:q, 1][0]), first_step([:q, 1][1])
p(vals[0].step(1) { |z| break z + 10 })
