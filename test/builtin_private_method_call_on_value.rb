# A Method of a builtin's private method called on the value it is bound to answers as CRuby's: Array's,
# String's and Hash's initialize and the copy family replace or set what the value holds, a plain object's
# answer nil or itself, Range's, Regexp's and Time's raise, and an UnboundMethod held in a local binds
# to a value of its class (bind_call too) or raises TypeError for another's
def t
  r = yield
  p r
rescue => e
  p [e.class, e.message]
end
s = +"ab"; t { s.method(:initialize).call; s }
t { s.method(:initialize).call("xy"); s }
t { s.method(:initialize).call("q", capacity: 10) }
h = {a: 1}; t { h.method(:initialize).call; h }
t { h.method(:initialize).call(5); [h, h[:zz]] }
t { h.method(:initialize).call { |hh, k| k }; [h, h[:zz]] }
a = [1, 2]; t { a.method(:initialize).call }
t { a.method(:initialize).call(2) { |i| i * 3 } }
t { a.method(:initialize).call([7]) }
t { (1..2).method(:initialize).call(1, 3) }
t { /a/.method(:initialize).call("b") }
t { Time.now.method(:initialize).call(2000) }
o = Object.new; t { o.method(:initialize).call }
t { o.method(:initialize_copy).call(Object.new).equal?(o) }
t { o.method(:initialize_copy).call(1) }
t { o.method(:initialize_copy).call(o).equal?(o) }
t { o.method(:respond_to_missing?).call(:x, false) }
t { a.method(:initialize_copy).call([9]) }
t { a.method(:initialize_copy).call("s") }
t { s.method(:initialize_copy).call("zz") }
t { s.method(:initialize_dup).call("zz2") }
t { s.method(:initialize_clone).call("zz3") }
t { h.method(:initialize_copy).call({b: 2}) }
m2 = [].method(:initialize)
u = m2.unbind
p u.bind([1]).owner
p((u.bind("s") rescue [$!.class, $!.message]))
p u.bind_call([2]).inspect rescue p $!.class
p [].method(:initialize_copy).unbind.bind_call([5], [6, 7])
k = Object.new.method(:respond_to_missing?).unbind
p k.bind("s").call(:x, true), k.bind("s").owner
