# An object with singleton methods that defines the name itself runs its own
# method, not its class's method_missing, read out of a box or typed.
class Hooked
  def method_missing(name, *args) = [:missing, name, args]
end
class Plain; end
own = Hooked.new
def own.pv(x) = [:own, x]
def boxed(o) = (o.pv(1) rescue $!.message.sub(/0x\h+/, "0x"))
p boxed(own), boxed(Hooked.new), boxed(Plain.new)
p [own, Hooked.new, 3].map { |e| e.pv(2) rescue $!.class }
def typed(o) = o.pv(3)
p typed(own), typed(Hooked.new)
p own.instance_of?(Hooked), [own, 1].map { |e| e.instance_of?(Hooked) }
