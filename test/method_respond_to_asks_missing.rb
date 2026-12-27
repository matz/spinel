# A Method of respond_to? asks the program's respond_to_missing? when it is
# called, as respond_to? does: one taken on an object of the class, on a
# value of several kinds, and with include_all.
class Plain
end
class Proxy
  def method_missing(name, *args, &blk)
  end
  def respond_to_missing?(name, priv = false) = name != :nope && (priv || name != :hidden)
end
all = [Plain.new, Proxy.new]
p all.map { |o| [o.respond_to?(:size), o.method(:respond_to?).call(:extra)] }
o = Proxy.new
m = o.method(:respond_to?)
p m.call(:nope), m.call(:hidden), m.call(:hidden, true), m.call(:to_s)
x = [o, 1][ARGV.size]
p x.method(:respond_to?).call(:extra)
