# Accessors named as methods every object has: hash, to_s, inspect, name; and Kernel's format, which the class still calls.
class H
  def on
    class << self; attr_accessor :hash, :to_s, :inspect, :name; end
    self.hash = 5
    self.to_s = "ts"
    self.inspect = "in"
    self.name = "nm"
    [hash, self.hash, name]
  end
end
x, y = H.new, H.new
p y.hash == y.hash, y.to_s.sub(/0x\h+/, "XX"), y.inspect.sub(/0x\h+/, "XX"), y.respond_to?(:name), H.name
p x.on, x.hash, x.to_s, "#{x}", x.name, y.hash == 5, y.to_s == "ts", H.name, H.to_s
p x
h = { x => 1 }
p h[x], h[y], y.dup.to_s == "ts", x.clone.to_s, x.dup.to_s == "ts"
begin
  y.name
rescue NoMethodError => e
  puts e.message
end
class Tx
  def on(v)
    class << self; attr_accessor :to_s, :hash; end
    @to_s = v
  end
end
class Ty < Tx
  def to_s = "Ty!"
  def inspect = "<Ty>"
end
i, j = Ty.new, Ty.new
p i.to_s, i.hash == i.hash, i.hash == j.hash
i.on("t")
p i.to_s, j.to_s, i, "#{i} #{j}"
q = Tx.new
q.on(3)
p q.to_s
puts [i, j].map(&:to_s)
class K
  def on
    class << self; attr_accessor :format; end
    self.format = 1
    format
  end
  def fmt(x) = format("%03d", x)
end
k = K.new
p k.fmt(5)
