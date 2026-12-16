# The boxed value carried out of the proc goes back into the method's
# own return slot, preserving a String's identity and an Integer's nil.
def via_proc(s)
  proc { return s }.call
  +"unused"
end

def maybe(n)
  proc { return n > 0 ? n : nil }.call
  42
end

s = +"live"
r = via_proc(s)
GC.start
r << "!"
p s, r.equal?(s), maybe(0), maybe(1)
