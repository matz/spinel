# Regression test for GC rooting of call-returned receivers when a later
# operand allocates via an interpolated String or Symbol.

def mk_str_hash = { "a" => 1, "b" => 2 }
def mk_sym_hash = { a: 1, b: 2 }
def mk_str_arr = ["a", "b", "c"]

k = :a
p [mk_str_hash["#{k}"], mk_str_hash.key?("#{k}"), mk_str_hash.has_key?("#{k}"),
   mk_str_hash.delete("#{k}"), mk_str_hash.assoc("#{k}")]
p [mk_str_hash.dup["#{k}"], mk_str_hash.merge(mk_str_hash)["#{k}"],
   mk_str_hash.to_a.to_h["#{k}"], Hash.new(0)["#{k}"], Hash.new { 9 }["#{k}"]]

p [mk_sym_hash[:"#{k}"], mk_sym_hash.key?(:"#{k}"), mk_sym_hash.has_key?(:"#{k}"),
   mk_sym_hash.delete(:"#{k}"), mk_sym_hash.assoc(:"#{k}")]

ms = "a"
mx = "n"
p(/(?<n>.)/.match(ms)["#{mx}"])

kz = "z"
p mk_str_arr.fill("#{kz}")
p mk_str_arr.dup.fill("#{kz}", 1, 2)
p mk_str_arr.fill("#{kz}", 0..1)

i = 1
k2 = "2"
s = "ab"
sym = :a
p [i.to_s <= "#{k2}", i.to_s < "#{k2}", i.to_s > "#{k2}", i.to_s >= "#{k2}", i.to_s <=> "#{k2}"]
p [i.to_s(2) <= "#{k2}", 1.5.to_s <= "#{k2}", sym.to_s <= "#{k2}", i.inspect <= "#{k2}",
   s.upcase <= "#{k2}", s.center(3) <= "#{k2}", format("%d", i) <= "#{k2}", ("%d" % i) <= "#{k2}",
   String(i) <= "#{k2}", [65].pack("C") <= "#{k2}"]
