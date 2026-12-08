# A rescue modifier whose expression answers nil without raising -- a while
# or until with no `break v`, or a plain begin ending in nil or in such a
# loop -- answers that nil, whatever the rescue arm's type: the slot joins
# the two, as a typed `if` does.
class RmObj; def to_s = "rm"; end

r1 = (while false do end) rescue (1..2)
p r1
r2 = (until true do end) rescue true
p r2
r3 = (while false do end) rescue :s
p r3
r4 = (while false do end) rescue "e"
p r4
r5 = (while false do end) rescue RmObj.new
p r5
r6 = (while false do end) rescue [1, 2]
p r6
r7 = (while false do end) rescue({ a: 1 })
p r7
r8 = (while false do end) rescue 5
p r8
r9 = (while false do end) rescue 2.5
p r9

# a sequence ending in a loop: the loop runs
k = 0
s1 = (k = 0; while k < 2 do k += 1 end) rescue "e"
p s1, k
j = 0
s2 = (j = 5; while j < 7 do j += 1 end) rescue (1..2)
p s2, j

# a valued break: the break's value
x = 0
v1 = (while x < 3 do x += 1; break x * 10 if x == 2 end) rescue "e"
p v1

# a plain begin ending in nil or in a loop
b1 = (begin; nil; end) rescue (1..2)
p b1
b2 = (begin; nil; end) rescue true
p b2
b3 = (begin; nil; end) rescue :s
p b3
b4 = (begin; nil; end) rescue RmObj.new
p b4
b5 = (begin; while false do end; end) rescue "e"
p b5
b6 = (begin; while false do end; end) rescue RmObj.new
p b6
n = 0
b7 = (begin; n += 1; while n < 3 do n += 1 end; end) rescue [1]
p b7, n

# the rescue arm still answers a raise
d = (begin; raise "x"; end) rescue RmObj.new
puts d
