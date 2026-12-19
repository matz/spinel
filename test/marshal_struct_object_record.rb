# spinel: not-cruby -- CRuby raises ArgumentError (dump format error) for an `o` record that names a Struct or Data class; Spinel wrote records that way before it wrote `S`, and still loads them
P = Struct.new(:x, :y)
D = Data.define(:m)
old = "\x04\bo:\x06P\a:\a@xi\x06:\a@yi\a"
r = Marshal.load(old)
p r, r.class
old_data = "\x04\bo:\x06D\x06:\a@mi\x06"
d = Marshal.load(old_data)
p d, d.frozen?
p Marshal.dump(r), Marshal.dump(d)
