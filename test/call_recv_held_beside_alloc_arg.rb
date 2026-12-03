# spinel: gc-stress
# A receiver that a call answers is held while an argument that allocates
# (an interpolated String or Symbol) is built: passed as a bare C argument,
# the receiver was collected first.
def mk = { "a" => 1, "b" => 2 }
def ms = { a: 1, b: 2 }
def ma = ["a", "b", "c"]
k = :a
p mk["#{k}"]
p mk.key?("#{k}")
p mk.include?("#{k}")
p mk.assoc("#{k}")
p mk.delete("#{k}")
p mk.dup["#{k}"]
p ms[:"#{k}"]
p ms.member?(:"#{k}")
p ms.assoc(:"#{k}")
s = "ab"
x = "n"
p(/(?<n>.)/.match(s)["#{x}"])
p(/(?<n>.)/.match(s)[:"#{x}"])
p s.match(/(?<n>.)/)["#{x}"]
p ma.fill("#{k}")
p ma.fill("#{k}", 1)
i = 1
p(i.to_s <= "#{k}")
p(i.to_s < "#{k}")
p(i.to_s > "#{k}")
p(1.5.to_s >= "#{k}")
p(format("%d", i) <= "#{k}")
bad = 0
3000.times do |j|
  v = ma.fill("#{j}")
  bad += 1 unless v == [j.to_s, j.to_s, j.to_s]
end
p bad
