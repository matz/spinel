# spinel: share
# spinel: gc-stress
# A String that has been hashed (so a kept hash may sit in its header)
# and then mutated must hash by its new bytes and encoding afterwards:
# every mutator invalidates the kept hash. Hash behavior is the only
# observable, so each mutation is followed by lookups under the old and
# the new content, and by .hash equality against a fresh equal String.

def check(label, value)
  puts "#{label}: #{value.inspect}"
end

# Append growth after the string was hashed as a lookup key.
h = {}
k = +"alpha"
h[k] = 1
check("append before", h[k])
k << "beta"
check("append after lookup new", h[k])
check("append after lookup old", h["alpha"])
h[k] = 2
check("append stored new", h["alphabeta"])
check("append stored old", h["alpha"])
check("append size", h.size)
check("append hash eq", k.hash == "alphabeta".hash)

# setbyte after hashing, including the tail of a long key.
h2 = {}
s = +"hello"
h2[s] = 10
check("setbyte before", h2[s])
s.setbyte(0, 72)
check("setbyte lookup new", h2[s])
check("setbyte lookup old", h2["hello"])
h2[s] = 11
check("setbyte stored new", h2["Hello"])
check("setbyte size", h2.size)
long = +"k"
long << ("x" * 200)
h2[long] = 12
check("long before", h2[long])
long.setbyte(200, 121)
check("long lookup new", h2[long])
h2[long] = 13
check("long stored new", h2[long.dup])
check("long hash eq", long.hash == long.dup.hash)

# []= splice, replace, clear, prepend, insert.
h3 = {}
t = +"abcdef"
h3[t] = 1
t[2] = "XY"
check("splice lookup new", h3[t])
h3[t] = 2
check("splice stored", h3["abXYdef"])
t.replace("zz")
check("replace lookup new", h3[t])
h3[t] = 3
check("replace stored", h3["zz"])
t.clear
check("clear lookup", h3[t])
h3[t] = 4
check("clear stored", h3[""])
t.prepend("pre")
check("prepend lookup", h3[t])
h3[t] = 5
check("prepend stored", h3["pre"])
t.insert(1, "INS")
check("insert lookup", h3[t])
h3[t] = 6
check("insert stored", h3["pINSre"])
check("mutators size", h3.size)

# In-place transforms after hashing.
h8 = {}
w = +"  aabbaa  "
h8[w] = 1
check("bang before", h8[w])
w.strip!
check("strip! lookup new", h8[w])
h8[w] = 2
check("strip! stored", h8["aabbaa"])
w.squeeze!
check("squeeze! lookup new", h8[w])
h8[w] = 3
check("squeeze! stored", h8["aba"])
w.tr!("ab", "xy")
check("tr! lookup new", h8[w])
h8[w] = 4
check("tr! stored", h8["xyx"])
w.delete!("x")
check("delete! lookup new", h8[w])
h8[w] = 5
check("delete! stored", h8["y"])
w.upcase!
check("upcase! lookup new", h8[w])
h8[w] = 6
check("upcase! stored", h8["Y"])
check("bang size", h8.size)
check("bang hash eq", w.hash == "Y".hash)

# force_encoding flips the hash of a non-ASCII string.
h4 = {}
u = "caf\xC3\xA9".dup
h4[u] = 7
check("enc utf8 lookup", h4[u])
u.force_encoding(Encoding::BINARY)
check("enc binary lookup same obj", h4[u])
check("enc binary lookup utf8 lit", h4["caf\xC3\xA9"])
h4[u] = 8
check("enc size", h4.size)
check("enc binary stored", h4["caf\xC3\xA9".b])
check("enc binary hash eq", u.hash == "caf\xC3\xA9".b.hash)
u.force_encoding(Encoding::UTF_8)
check("enc back lookup", h4[u])
check("enc back size", h4.size)
check("enc back hash eq", u.hash == "caf\xC3\xA9".hash)

# encode! retagging in place (ASCII content: the hash is the same in
# either encoding, so the entry must still be found).
h5 = {}
v = +"plain"
h5[v] = 9
check("encode before", h5[v])
v.encode!(Encoding::BINARY)
check("encode binary lookup", h5[v])
check("encode binary encoding", v.encoding.name)
v.encode!(Encoding::UTF_8)
check("encode back lookup", h5[v])
check("encode size", h5.size)

# Embedded NUL keys stay distinct and survive mutation.
h6 = {}
n = "a\x00b".dup
h6[n] = 1
h6["a"] = 2
check("nul lookup", h6[n])
check("nul plain lookup", h6["a"])
n.setbyte(2, 99)
check("nul mutated lookup", h6[n])
h6[n] = 3
check("nul mutated stored", h6["a\x00c"])
check("nul size", h6.size)
check("nul hash eq", n.hash == "a\x00c".hash)

# Frozen keys across grow / delete / rehash.
h7 = {}
i = 0
while i < 300
  h7[("frozen_key_" + i.to_s).freeze] = i
  i += 1
end
sum = 0
i = 0
while i < 300
  sum += h7["frozen_key_" + i.to_s]
  i += 1
end
check("frozen sum", sum)
i = 0
while i < 300
  h7.delete("frozen_key_" + i.to_s) if i % 3 == 0
  i += 1
end
check("frozen size after delete", h7.size)
check("frozen deleted lookup", h7["frozen_key_0"])
check("frozen kept lookup", h7["frozen_key_1"])
h7.rehash
check("frozen rehash lookup", h7["frozen_key_299"])

# Mutable built-up keys across grow / delete / reinsert: the stored
# frozen copies are probed by fresh equal strings.
h9 = {}
keys = []
i = 0
while i < 400
  kk = +"mutable_key_"
  kk << i.to_s
  kk << ("z" * 40)
  keys << kk
  h9[kk] = i
  i += 1
end
sum = 0
keys.each { |kk| sum += h9[kk.dup] }
check("mutable sum", sum)
i = 0
while i < 400
  h9.delete(keys[i]) if i % 4 == 0
  i += 1
end
check("mutable size after delete", h9.size)
check("mutable deleted lookup", h9[keys[0]])
check("mutable kept lookup", h9[keys[1]])
h9[keys[0]] = 99
check("mutable reinsert", h9[keys[0].dup])

# A scan after an in-place mutation sees the new content.
sc = +"a1 b2 c3"
check("scan before", sc.scan(/[a-z][0-9]/))
sc.setbyte(0, 122)
check("scan after setbyte", sc.scan(/[a-z][0-9]/))
sc.replace("x9 y8")
check("scan after replace", sc.scan(/[a-z][0-9]/))

# Mutators that write through a buffer or a byte splice invalidate too.
pb = +"pack_target_string"
pb.hash
[65].pack("C", buffer: pb)
check("pack buffer lookup old", { "pack_target_string" => 1 }[pb])
check("pack buffer hash", pb.hash == "pack_target_stringA".hash)

bs = +"0123456789"
bs.hash
bs.bytesplice(2, 3, "XYZ")
check("bytesplice", bs)
check("bytesplice hash", bs.hash == "01XYZ56789".hash)

ab = +"append"
ab.hash
ab.append_as_bytes(33, "x")
check("append_as_bytes", ab)
check("append_as_bytes hash", ab.hash == "append!x".hash)

ib = +"iobuffer_target"
ib.hash
IO::Buffer.for(ib) { |b| b.set_string("IOBUFFER_TARGET") }
check("iobuffer", ib)
check("iobuffer hash", ib.hash == "IOBUFFER_TARGET".hash)

# A gsub walk raises when the block writes the subject, even with the
# same byte and a hash lookup in between, at any subject size.
def gsub_walk_result(size, diff_byte)
  s = +("a" * size)
  s.gsub(/a/).with_index do |_, _i|
    s.setbyte(0, diff_byte ? 98 : 97)
    _ = s.hash
    "b"
  end
  "ok"
rescue RuntimeError => e
  "raised:#{e.message}"
end

check("gsub walk 100 same", gsub_walk_result(100, false))
check("gsub walk 100 diff", gsub_walk_result(100, true))
check("gsub walk 700 same", gsub_walk_result(700, false))
check("gsub walk 700 diff", gsub_walk_result(700, true))

# A scan block that writes the subject sees the new bytes afterwards.
sc2 = +"a1 b2 c3"
seen = []
sc2.scan(/[a-z][0-9]/) do |m|
  seen << m
  sc2.setbyte(3, 122) if seen.size == 1
  _ = sc2.hash
end
check("scan block mutation", seen)

# Slicing with a nil key (or a String|nil value) slices nothing.
arr = %w[x y]
hsi = { "x" => 1 }
check("slice nil strint", hsi.slice(arr[5]))
hss = { "x" => "v" }
check("slice nil strstr", hss.slice(arr[5]))
hsp = {}
hsp["x"] = :v
check("slice nil strpoly", hsp.slice(arr[5]))
kn = arr.size > 5 ? arr[0] : nil
check("slice nil local", hsi.slice(kn))

fk = String.new("slice_key").freeze
mk = String.new("slice_key")
mk_bin = String.new("slice_key").force_encoding(Encoding::BINARY)
h_si = { fk => 1 }
h_ss = { fk => "v" }
h_sp = { fk => :v }
h_pp = { fk => 1, 2 => :two }
check("slice strint mut identity", h_si.slice(mk).keys[0].equal?(h_si.keys[0]))
check("slice strstr mut identity", h_ss.slice(mk).keys[0].equal?(h_ss.keys[0]))
check("slice strpoly mut identity", h_sp.slice(mk).keys[0].equal?(h_sp.keys[0]))
check("slice polypoly mut identity", h_pp.slice(mk).keys[0].equal?(h_pp.keys[0]))
check("slice strint mut encoding", h_si.slice(mk_bin).keys[0].encoding.name)
check("slice strstr mut encoding", h_ss.slice(mk_bin).keys[0].encoding.name)
check("slice strpoly mut encoding", h_sp.slice(mk_bin).keys[0].encoding.name)
check("slice polypoly mut encoding", h_pp.slice(mk_bin).keys[0].encoding.name)
