# spinel: int64
# step with a block on a Bignum that no literal and no typed call makes: it
# comes out of a container, or of a boxed call
v = [-1].pack("q").unpack1("Q")
v.step(v) { |x| p x }
v = [-1].pack("q").unpack("Q")[0]
v.step(v) { |x| p x }
v.step(v + 2, 2) { |x| p x }
h = { a: [-1].pack("q").unpack("Q") }
h[:a].first.step(by: -1, to: h[:a][0] - 1) { |x| p x }
v = [1e25, "s"][0].divmod(7).first
v.step(v) { |x| p x }
v = Integer.sqrt(10**50)
[v, "s"][0].step(v) { |x| p x }
pr = proc { |x| p [x] }
[-1, 1].pack("qq").unpack("QQ").each { |e| e.step(e, &pr) }
