# UnboundMethods of two names of one builtin method are equal also when
# the receiver is a local that may hold nil (a boxed value).
a = [1, 2]
a = (a.equal?(a) ? a : nil)
p a.method(:size).unbind == a.method(:length).unbind
p a.method(:size) == a.method(:length)
p a.method(:size).unbind == a.method(:first).unbind
p a.method(:size).unbind.hash == a.method(:length).unbind.hash
b = [1, 2]
p b.method(:size).unbind == b.method(:length).unbind
p a.method(:size).unbind == b.method(:length).unbind

h = { k: 1 }
h = (h.equal?(h) ? h : nil)
p h.method(:size).unbind == h.method(:length).unbind
s = +"ab"
s = (s.equal?(s) ? s : nil)
p s.method(:size).unbind == s.method(:length).unbind
