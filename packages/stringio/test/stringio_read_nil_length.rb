# StringIO#read(nil) reads to the end, as read with no length does, the
# nil written or held in a local.
require "stringio"
s = StringIO.new("abc")
p s.read(nil)
t = StringIO.new("xyz")
n = nil
p t.read(n)
u = StringIO.new("hello")
p u.read(2), u.read, u.read(nil), u.read(3)
