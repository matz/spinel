# a receiverless respond_to? in a class's method runs the respond_to? the
# program gives Object, a module Object includes, Kernel or a superclass

class Object
  def respond_to?(s, *) = s == :zz || super
end

class Probe
  def ask_zz = respond_to?(:zz)
  def ask_nope = respond_to?(:nope_nothing)
  def ask(n) = respond_to?(n)
  def ask_str = respond_to?("zz")
end

pr = Probe.new
p pr.ask_zz, pr.ask_nope, pr.ask(:zz), pr.ask(:nope_nothing), pr.ask_str
p pr.respond_to?(:zz)
