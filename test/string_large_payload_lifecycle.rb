# Large String payloads: built by appending past 64 KB, copied, kept and
# dropped across full collections, read back whole.
big = +""
2000.times { big << ("0123456789" * 10) }
puts big.bytesize
puts big[100_000, 10]

copies = []
50.times { |i| copies << (("y" * 70_000) + i.to_s) }
GC.start
puts copies.map(&:bytesize).sum
puts copies[17].end_with?("17")

d = big.dup
b = big.b
d << "tail"
puts d.bytesize, b.bytesize, b.encoding
puts big == b

copies = nil
d = nil
GC.start
GC.start

grown = +"start"
i = 0
while grown.bytesize < 300_000
  grown << grown[0, 4096]
  i += 1
end
puts i, grown.start_with?("start")
s = "z" * 100_000
s << "end"
puts s[-3..]
puts big.sum
