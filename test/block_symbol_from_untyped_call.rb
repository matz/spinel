# A Symbol a program method answers, taken out of its Array and passed as a
# block, where the call's method is found by its name alone: `&.` on a value
# of several classes, a Method made in place, and method_missing's answer
# held in a Struct. A Proc in the same place is called as it is.
Held = Struct.new(:cb, :x)
class Two
  def initialize(n) = @n = n
  def pick(a, r) = [a, @n, r]
  def method_missing(nm, *a) = [nm, @n, a.size]
  def respond_to_missing?(*) = true
end
class One
  def initialize(n) = @n = n
  def pick(a, r) = [a, @n, r]
  def method_missing(nm, *a) = [nm, @n, a.size]
  def respond_to_missing?(*) = true
end
class Odd
  def pick = [0, :to_sym]
end

def safe(o)
  a, cb, r = o&.pick("v", 1)
  pr = cb.to_proc
  p [a, r, pr.lambda?, pr.call("aB")], ["aB", "cD"].map(&cb)
end
def safe_held(o)
  h = Held.new((o&.pick("v", 1))[1], 1)
  p ["qR"].map(&h.cb)
end
def bound(o)
  a, cb, r = o.method(:pick).call("v", 1)
  p a, r, ["aB"].map(&cb)
end
def bound_each(o)
  o.method(:pick).call("v", 1).each_with_index { |e, i| p ["sT"].map(&e) if i == 1 }
  [o.public_method(:pick).call("v", 1)].each { |_, cb, _| p ["uV"].map(&cb) }
end
def missing_held(o)
  h = Held.new((o.gone("v", 1))[1], 1)
  p ["wX"].map(&h.cb)
end
[Two.new(:upcase), One.new(:downcase), Two.new(proc { |s| s + "!" }), One.new(:reverse)].each do |o|
  safe(o)
  safe_held(o)
  bound(o)
  bound_each(o)
  missing_held(o)
end
p Odd.new.pick
