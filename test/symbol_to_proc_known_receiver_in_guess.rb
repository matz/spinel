class Outer
  def [](v) = v
end
class Inner
  def fetch(v) = v
end
outer = Outer.new
inner = Inner.new
f = outer[inner.fetch(:upcase)]
p f.to_proc.call("ab")
f = outer[->(s) { s * 2 }]
p f.to_proc.call("ab")
