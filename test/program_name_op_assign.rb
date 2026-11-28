# $0 and $PROGRAM_NAME with +=, ||=, &&=, a multiple assignment and <<: one
# String, which a write replaces and which is frozen.
p $0.class
$0 += "!"
p $0.end_with?("!")
$0 = "renamed"
$0 += "!"
p $0, $PROGRAM_NAME
$PROGRAM_NAME += "?"
p $0
p($0 ||= "unused")
$0 &&= "anded"
p $0
r = ($0 += "+")
p r
$0, x = "multi", 1
p $0, x
begin
  $0 << "z"
rescue FrozenError => e
  p e.class
end
p $0.frozen?

# an op-assign inside another one's value
$0 = "a"
$0 += $0 += "!"
p $0

# nil and an Integer raise TypeError, and $0 keeps its value
[-> { $0 = nil }, -> { $0 = 5 }, -> { a, $0 = [] }].each do |f|
  begin
    f.call
  rescue TypeError => e
    p e.message
  end
  p $0
end

# $0 holds its own copy of the String it is given
s = +"abc"
$0 = s
s.setbyte(0, 65)
p $0
t = +"def"
$0, x = t, 1
t.upcase!
p $0
begin
  $0 << "z"
rescue FrozenError => e
  p e.class
end

# a Class raises TypeError too, in a plain write and a multiple assignment
$0 = "kept"
[-> { $0 = String }, -> { $0, x = Comparable, 1 }].each do |f|
  begin
    f.call
  rescue TypeError => e
    p e.message
  end
  p $0
end

# a boxed Encoding is not a String either: TypeError, and $0 stays
vals = [Encoding::UTF_8, "x"]
before = $0
begin
  $0 = vals[0]
rescue TypeError => e
  p e.message
end
p $0 == before

# a method whose last statement writes $0 returns the program name
def rename_to(s)
  $0 = s
end
p rename_to("tail")

# the write returns the assigned String, which stays unfrozen
r = rename_to(+"tail2")
r << "!"
p r
r = ($0 = +"value")
r << "?"
p r, $0

# a splat into $0 collects an Array, which is not a String
begin
  *$0 = ["x"]
rescue TypeError => e
  p e.message
end
p $0

# the copy $0 takes allocates: the other targets' values stay rooted
# (SPINEL_GC_STRESS=2 found the second one collected)
50.times do |i|
  $0, x = +"first#{i}", +"second#{i}"
  pad = Array.new(20) { |j| "pad#{j}" * 3 }
  raise "lost #{x.inspect}" unless x == "second#{i}" && $0 == "first#{i}" && pad.size == 20
end
p $0
