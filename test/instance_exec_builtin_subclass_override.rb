# A boxed instance of an Array, String or Hash subclass runs the subclass's own instance_exec.
class A < Array
  def instance_exec(*) = (yield :own)
end
class St < String
  def instance_exec(*) = (yield :st)
end
class Hs < Hash
  def instance_exec(*) = (yield :hs)
end
[A.new, St.new("q"), Hs.new, 1, "s", {}].each { |x| p x.instance_exec(5) { |v| v } }
