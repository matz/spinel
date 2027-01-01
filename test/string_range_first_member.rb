# the first member an endless String Range hands its block is a String of its own, not the Range's begin
def frozen(s) = s.freeze
b = frozen("a".dup)
(b..).each { |x| x << "z"; p x; break }
for x in (b..) do x << "z"; p x; break end
(b..).step(2) { |x| x << "z"; p x; break if x > "b" }
(b..).each_with_index { |x, i| x << "z"; p [x, i]; break }
p((b..).map { |x| x << "z"; break x })
(b..).each { |*x| x[0] << "z"; p x; break }
r = (b..)
r.each { |x| p x.frozen?, x.equal?(r.begin); break }
def walk(r) = r.each { |x| yield x }
walk(b..) { |x| x << "z"; p x; break }
("a"..).each { |x| x << "z"; p x; break if x > "b" }
(frozen("a\0b".dup)..).each { |x| x << "z"; p x; break if x.size > 4 || x > "a\0c" }
p b, r
