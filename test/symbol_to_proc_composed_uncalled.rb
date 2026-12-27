# a local that held a Symbol made at run time and then one of an Array's: the
# proc, composed before any call of it is seen, still sends to any receiver
s = "upcase".to_sym
p s.to_proc.call("mn")
s = [:size, :reverse][1]
r = s.to_proc >> :to_s.to_proc
p r.call("mn"), r.call([1, 2])
p (s.to_proc >> :size.to_proc).call("abc")
p s.to_proc.curry.call("op")
