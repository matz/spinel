class Probe
  def f = :yes
end
def argument(n)
  p n
  n
end
k = nil
p((k.instance_method(:f, argument(1)) rescue $!.class))
[Probe].each { |x| k = x }
p((k.instance_method(:f, argument(2)) rescue $!.class))
p((k.instance_method rescue $!.class))
p((k.public_instance_method(:f, argument(3)) rescue $!.class))
p k.instance_method(:f).owner

module Mix
  def f = :yes
end
v = nil
[Mix].each { |x| v = x }
p((v.instance_method(:f, argument(4)) rescue $!.class))
p((v.public_instance_method rescue $!.class))
p((v.instance_method(:f, raise("early")) rescue $!.class))
p v.instance_method(:f).owner
