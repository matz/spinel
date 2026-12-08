# A class with respond_to_missing? beside another class's respond_to?: the
# respond_to? of R1's instances calls R1's respond_to_missing? for a name
# that matches none of R1's methods.
class R1
  def respond_to_missing?(n, all = false) = n.to_s.start_with?("dyn_") || (all && n == :hid) || super
  def chk(n) = respond_to?(n)
  def chk_all(n) = respond_to?(n, true)
  def real = 1
end
class R2
  def respond_to?(n, all = false) = n == :r2 || super
  def respond_to_missing?(n, all = false) = n == :m2 || super
  def chk(n) = respond_to?(n)
end
p R1.new.chk(:dyn_a)
p R1.new.chk(:real)
p R1.new.chk(:nope)
p R1.new.chk(:hid)
p R1.new.chk_all(:hid)
p R1.new.respond_to?(:dyn_q)
p R1.new.respond_to?(:hid)
p R1.new.respond_to?(:hid, true)
p R1.new.respond_to?(:nope)
p R2.new.respond_to?(:r2)
p R2.new.respond_to?(:m2)
p R2.new.respond_to?(:dyn_a)
p R2.new.chk(:m2)
p R2.new.chk(:r2)
p R2.new.chk(:nope)
