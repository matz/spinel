# A block reads the $~ of the method that made it, also when that method has
# returned: with a match, with none, and with one that the block makes.
def none = -> { $~ && $~[0] }
def none_after(s) = (s =~ /zzz/; -> { $~ })
def one(s) = (s =~ /b(.)/; -> { [$~ && $~[0], $1, $`, $'] })
def write(s) = -> { s =~ /(\d+)/; [$~ && $~[0], $1] }
def two = [-> { "k1 v2" =~ /(\w)(\d) (\w)(\d)/ }, -> { [$~&.captures, $2, $4] }]
def many(s) = (s =~ /(.)(.)(.)(.)(.)(.)(.)(.)(.)(.)(.)(.)/; -> { [$~.captures.size, $12] })

"outer" =~ /ut/
p none.call, none_after("abc").call, one("abcd").call, one("xyz").call, $~[0]
w = write("n 42 m")
p w.call, w.call, $~[0]
set, get = two
p get.call, set.call, get.call, $~[0]
p many("abcdefghijklmnop").call, $~[0]

kept = 300.times.map { |i| i % 3 == 0 ? one("ab#{i % 10}") : none }
GC.start
500.times { |i| one("ab#{i}") }
GC.start
p kept.each_with_index.count { |b, i| b.call == (i % 3 == 0 ? ["b#{i % 10}", (i % 10).to_s, "a", ""] : nil) }
p $~[0]

# two threads that call one block write the same registers
b = write("a 7 b")
p 4.times.map { Thread.new { 50.times.map { b.call }.uniq } }.map(&:value).uniq

def wide
  text = "x" * 40
  text =~ Regexp.new("(x)" * 40)
  -> { [$~.size, $~[40]] }
end
reader = wide
GC.start
p reader.call
