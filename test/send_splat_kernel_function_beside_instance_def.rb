# `t.__send__(m, *args)` on a receiver that may be an instance of a class
# defining its own Integer or Float: the others take Kernel's function, as
# the fixed-count call does, each count of the list its own arm and any
# other count Kernel's ArgumentError. A public_send still refuses Kernel's.
class Sub
  def Integer(*a) = "Sub#Integer#{a.inspect}"
  def Float(*a) = "Sub#Float#{a.inspect}"
end
class Plain; end
def via(t, m, *args) = t.__send__(m, *args)
def pub(t, m, *args) = t.public_send(m, *args)
[Sub.new, Plain.new].each do |t|
  p via(t, :Integer, "12")
  p via(t, :Integer, "ff", 16)
  p via(t, :Float, "1.5")
end
p((via(Plain.new, :Integer) rescue $!.message))
p((via(Plain.new, :Float, "1", 2) rescue $!.message))
p pub(Sub.new, :Integer, "1")
p((pub(Plain.new, :Integer, "1") rescue $!.class))
