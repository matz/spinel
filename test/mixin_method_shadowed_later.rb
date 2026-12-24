module Mo; def go = :mod; end
class K; include Mo; end
def m(o) = o.go
p m(K.new)
class K; def go = :own; end
p m(K.new)
