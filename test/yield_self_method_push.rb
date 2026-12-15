class Object
  def tap2
    yield self
    self
  end
end

a = [1]; a.tap2 { |x| x.push(:sym) }; p a
b = [1]; b.send(:tap2) { |x| x << "s" }; p b
c = [1]; c.public_send(:tap2) { |x| x.push(:sym) }; p c
d = [1]; d.__send__(:tap2) { |x| x.push(2.5) }; p d
e = [1]; e.public_send(:tap2) { |x| x.push("s") }; p e
f = [1]; f.tap2 { |x| x[0] = :first }; p f
g = [1]; g.tap2 { |x| x.concat(["t"]) }; p g
h = {a: 1}; h.public_send(:tap2) { |x| x[:b] = "s" }; p h
i = [1]; i.tap2 { |x| x.push(2) }; p i
