# Time#_dump and Time._load: Marshal's 8 bytes of a Time
t = Time.at(946812800).gmtime
s = t.send(:_dump)
p s.instance_of?(String), s.bytesize
p s == [3222863947, 2235564032].pack("VV")
p s.unpack("VV")
u = Time.utc(2000, 1, 15, 20, 1, 1, 203)
d = u.send(:_dump)
v = Time.send(:_load, d)
p v == u, v.utc?, v.usec
l = Time.local(2000, 1, 15, 20, 1, 1)
w = Time.send(:_load, l.send(:_dump))
p w == l, w.utc?
old = [l.to_i, 500].pack("VV")
o = Time.send(:_load, old)
p o.to_i == l.to_i, o.usec, o.utc?
@t = Time.at(946812800)
@t = @t.gmtime
@s = @t.send(:_dump)
p @s.unpack("VV")
