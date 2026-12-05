# A Struct.new in a non-value position of a constant write (a non-last
# statement of a sequence, or an if predicate) must stay anonymous rather than
# taking the constant's name when the constant write runs.
s1 = nil
C1 = (s1 = Struct.new(:a); 1)
s2 = nil
C2 = if (s2 = Struct.new(:a)) then 2 else 3 end
flag = (1 + 1 == 2)
C3 = if flag then Struct.new(:a) else Struct.new(:b) end
# Bare non-final statement and bare predicate outside any write value:
C4 = (Struct.new(:a); 1)
C5 = if Struct.new(:a) then 2 else 3 end
C6 = (Struct.new(:a); Struct.new(:b))
C7 = if Struct.new(:a) then Struct.new(:c) else Struct.new(:d) end
puts "#{C1},#{s1.name.inspect}"
puts "#{C2},#{s2.name.inspect}"
puts "#{C3.name},#{C3.new(9).a}"
puts "#{C4},#{C5}"
puts "#{C6.name},#{C6.new(1).b}"
puts "#{C7.name},#{C7.new(2).c}"
