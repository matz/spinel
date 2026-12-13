# spinel: share
# A String key inserted while another thread rewrites the source String
# (replace, force_encoding) must land in the bucket of the bytes actually
# copied: the stored frozen key hashes like its dup and is found by it.
# The mutator flips between two states, so every stored key is one of
# them (or a torn mix under the same hash), and the checks are exact.

def race_check(label, flipper, source)
  bad = 0
  stop = false
  started = false
  t = Thread.new do
    while !stop
      started = true
      flipper.call
    end
  end
  Thread.pass until started
  3000.times do
    h = {}
    h[source] = 1
    k = h.keys[0]
    bad += 1 if k.hash != k.dup.hash || h[k.dup] != 1
  end
  stop = true
  t.join
  puts "#{label}: #{bad}"
end

s2 = +("a" * 64)
a_str = "a" * 64
b_str = "b" * 64
race_check("replace race", -> { s2.replace(b_str); s2.replace(a_str) }, s2)

s = "caf\xC3\xA9".dup
race_check("encoding race", -> { s.force_encoding(Encoding::BINARY); s.force_encoding(Encoding::UTF_8) }, s)

# The same discipline on the other insert paths that copy a String key:
# StrStrHash#set, Hash#invert, and Hash#slice (typed and poly tables).
# Slice stores the entry its one probe matched, so a present key is
# always found by its dup with the matched value.
def race_check2(label, flipper)
  bad = 0
  stop = false
  started = false
  t = Thread.new do
    while !stop
      started = true
      flipper.call
    end
  end
  Thread.pass until started
  3000.times do
    bad += 1 unless yield
  end
  stop = true
  t.join
  puts "#{label}: #{bad}"
end

s3 = +("a" * 64)
race_check2("strstr set race", -> { s3.replace(b_str); s3.replace(a_str) }) do
  h = {}
  h[s3] = "val"
  k = h.keys[0]
  k.hash == k.dup.hash && h[k.dup] == "val"
end

race_check2("strstr invert race", -> { s3.replace(b_str); s3.replace(a_str) }) do
  h = {}
  h["val"] = s3
  inv = h.invert
  k = inv.keys[0]
  k.hash == k.dup.hash && inv[k.dup] == "val"
end

race_check2("slice race", -> { s3.replace(b_str); s3.replace(a_str) }) do
  h = {}
  h[s3] = 1
  h["other"] = 2
  sl = h.slice(s3)
  k = sl.keys[0]
  k.nil? || (k.hash == k.dup.hash && sl[k.dup] == 1)
end

race_check2("poly slice race", -> { s3.replace(b_str); s3.replace(a_str) }) do
  h = {}
  h[s3] = 1
  h[7] = 2
  sl = h.slice(s3)
  k = sl.keys[0]
  k.nil? || (k.hash == k.dup.hash && sl[k.dup] == 1)
end
