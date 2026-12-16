# A call on the memo of each_with_object over an empty Array, whose value
# is the memo, passed to a method another call types with a String or an
# Integer: the parameter holds either, and the Array is passed as it is.
def id(v) = v
id("s") if ARGV.size > 99
m = []
p [1].each_with_object(m) { |e, a| id(a << e) }
m2 = []
p [1, 2].each_with_object(m2) { |e, a| id(a.push(e)) }
m3 = []
p [3].each_with_object(m3) { |e, a| id(a.concat([e])) }
m4 = []
p [4].each_with_object(m4) { |e, a| id(a.itself) }
m5 = []
[5].each_with_object(m5) { |e, a| id(a << e) }
p m5
def id2(v) = v
id2(1) if ARGV.size > 99
m6 = []
p [6].each_with_object(m6) { |e, a| id2(a << e) }
