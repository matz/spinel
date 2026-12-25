# overlap? and cover? with a Range of Times or of the program's objects
p (Time.at(1)..Time.at(3)).overlap?(Time.at(2)..Time.at(4)), (Time.at(1)...Time.at(2)).overlap?(Time.at(2)..Time.at(4)), (1..2).overlap?(3..4), ("a".."c").overlap?("b".."d"), ((1..2).overlap?(3) rescue $!.message)
V = Struct.new(:n) { include Comparable; def <=>(o) = o.is_a?(V) ? n <=> o.n : nil; def succ = V.new(n + 1) }
p (V.new(1)..V.new(3)).overlap?(V.new(3)..V.new(4)), (V.new(1)...V.new(3)).overlap?(V.new(3)..V.new(4)), (V.new(5)..V.new(3)).overlap?(V.new(1)..V.new(9)), (V.new(1)..V.new(2)).overlap?(1..2)
p (Time.at(1)..).overlap?(..Time.at(5)), (Time.at(1)..Time.at(3)).overlap?(1..3), ((Time.at(1)..Time.at(3)).overlap?(nil) rescue $!.message)
r = Time.at(1)..Time.at(9)
p r.cover?(Time.at(2)...Time.at(3)), r.cover?(Time.at(2)..Time.at(10)), r === Time.at(3), r.cover?(Time.at(2)..)

# two endless Ranges compare by exclude_end?
t = Time.at(3)
p((t...nil).cover?(t..nil), (t..nil).cover?(t...nil), (t...nil).cover?(t...nil), (t...nil).cover?(t..(t + 1)))
p((3...nil).cover?(3..nil), (3..nil).cover?(3...nil), (3...nil).cover?(3...nil), (3...nil).cover?(3..5))
p((nil...nil).cover?(nil..nil), (nil...3).cover?(nil..3), (nil..3).cover?(nil...3))
