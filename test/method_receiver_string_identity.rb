# Method#receiver on a String receiver consumed as a String handle.
def recv_mut(s)
  m = s.method(:upcase)
  r = m.receiver
  r << "!"
  r
end

ms = +"abc"
p recv_mut(ms)
p ms
