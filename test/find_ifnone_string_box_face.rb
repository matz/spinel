# Array#find(ifnone) over a String Array: no param, a typed param, a boxed param
a = [+"a", +"bb", +"ccc"]
none = -> { "none" }
r1 = a.find(none) { true }
p r1
p r1.equal?(a[0])
r2 = a.find(none) { |s| s.size == 2 }
p r2
p r2.equal?(a[1])
r3 = a.find(none) { |s| s.size > 5 }
p r3
r4 = a.find(none) { |s| s = 1 if s.size == 9; s.is_a?(String) && s.size == 3 }
p r4
p r4.equal?(a[2])
r5 = a.find(none) { |s| s << "!"; s.size == 4 }
p r5
p a
n2 = nil
r6 = a.find(n2) { |s| s == "zz" }
p r6
r7 = a.find(none) { |s| x = s; x = 5 if s.empty?; x == "bb!" }
p r7
