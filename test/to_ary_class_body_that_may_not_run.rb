# A class whose one body may not run, or may run more than once (under a
# condition, in an iterator's block, in a lambda or a proc), has its methods
# once it exists: an implied conversion of its object calls them.

if ARGV.empty?
  class UnderIf; def to_ary = [5, 5]; end
end
e, f = UnderIf.new
p [e, f]

made = -> { class InLambda; def to_ary = [7, 8]; end }
made.call
a, b = InLambda.new
p [a, b]

pr = proc { [1].each { class InProcEach; def to_ary = [1, 0]; end } }
pr.call
c, d = InProcEach.new
p [c, d]

2.times { class TwiceRun; def to_ary = [2, 2]; end }
a, b = TwiceRun.new
p [a, b]

1.times do
  class BeforeBreak; def to_ary = [3, 4]; end
  break
end
x, y = BeforeBreak.new
p [x, y]
x, (y, z) = 0, BeforeBreak.new
p [x, y, z]

if ARGV.empty?
  module MixedIn; def to_ary = [1, 2]; end
end
class TakesMixin; include MixedIn; end
a, b = TakesMixin.new
p [a, b]

-> { class Shown; def to_s = "shown"; def inspect = "Shown!"; end }.call
puts "#{Shown.new}"
p Shown.new

2.times { class Joins; def to_str = "j"; end }
p "x" + Joins.new

[1].each { class Mapper; def to_proc = proc { |v| v * 10 }; end }
p [1, 2].map(&Mapper.new)

if ARGV.empty?
  class EarlyObject
    a, b = new
    p [a.class, b]
    def to_ary = [9, 9]
  end
end

begin
  class RaisesFirst
    raise "x" if ARGV.empty?
    def to_ary = [1, 2]
  end
rescue
end
a, b = RaisesFirst.new
p [a.class, b]

class Before; end
0.times { class Before; def to_ary = [0, 0]; end }
a, b = Before.new
p [a.class, b]
