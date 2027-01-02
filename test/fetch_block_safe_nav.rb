# a fetch block whose value is a call on self with `&.`: nil where self is, though no method has the name
H = { 1 => 2 }
A = [1, 2]
def t
  p yield
rescue Exception => e
  puts "#{e.class}: #{e.message[0, 40]}"
end
class Object
  def s1(k) = H.fetch(k) { self&.nope }
  def s2(k) = A.fetch(k) { self&.nope }
  def s3(k) = H.fetch(k) { (self&.nope) }
  def s4(k) = H.fetch(k) { k > 5 ? self&.nope : raise("y") }
  def s5(k) = H.fetch(k) { self&.raise("x") }
  def s7(k) = (k > 5 ? 1 : self&.nope)
  def s6(k) = H.fetch(k) { self&.send(:raise, "x") }
end
t { [nil.s1(9), nil.s1(1)] }
t { [nil.s2(9), nil.s2(1)] }
t { [nil.s3(9), nil.s3(1)] }
t { [nil.s4(9), nil.s4(1)] }
t { nil.s4(2) }
t { [nil.s7(9), nil.s7(1)] }
t { [nil.s5(9), nil.s5(1)] }
t { [nil.s6(9), nil.s6(1)] }
t { 5.s1(1) }
t { 5.s2(0) }
def top(k) = H.fetch(k) { self&.nope }
t { nil.instance_eval { top(9) } }
t { top(1) }
# ...nor a method that raises for the literal it is handed
class Object
  def check(ok) = (raise "c" unless ok; 1)
  def l1(k) = H.fetch(k) { self&.check(false) }
  def l2(k) = A.fetch(k) { self&.check(false) }
  def l3(k) = H.fetch(k) { self&.send(:check, false) }
  def l4(k) = (k > 5 ? 1 : self&.check(nil))
  def l5(k) = (k > 5 ? 1 : self&.send(:raise, "x"))
  def l6(k) = H.fetch(k) { Kernel&.raise("k") }
end
t { [nil.l1(9), nil.l1(1)] }
t { [nil.l2(9), nil.l2(1)] }
t { [nil.l3(9), nil.l3(1)] }
t { [nil.l4(9), nil.l4(1)] }
t { [nil.l5(9), nil.l5(1)] }
t { 5.l1(9) }
t { 5.l4(1) }
t { 5.l6(9) }
t { 5.l6(1) }
