# A private top-level def does not answer a receiver call on an object with
# singleton methods whose class has method_missing: the hook answers, before
# the def is made and after, for a typed and a boxed receiver alike.
class Hooked
  def method_missing(name, *args) = [:missing, name, args]
  def respond_to_missing?(name, priv = false) = true
end
class Sub < Hooked; end
class Plain; end
one = Hooked.new
def one.extra = 1
two = Sub.new
def two.extra = 2
def typed(o) = (o.pv(1) rescue $!.message.sub(/0x\h+/, "0x"))
def boxed(o) = (o.pv(2) rescue $!.message.sub(/0x\h+/, "0x"))
p typed(one)
p [boxed(one), boxed(two), boxed(Hooked.new), boxed(Plain.new), boxed(nil)]
def pv(x) = [:pv, x]
p typed(one)
p [boxed(one), boxed(two), boxed(Hooked.new), boxed(Plain.new), boxed(nil)]
