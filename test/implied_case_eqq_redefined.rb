# A when clause's and a pattern's implied === call the version live where
# they run, an object's own and a class's self.===, boxed, inherited, in a
# block, two in one statement and in a reopening loop, as the explicit
# call does.

class Mt
  def initialize(v) = @v = v
  def ===(o) = o == @v
end
X = Mt.new(1)
Y = Mt.new(2)
def two(x) = [(case x when X then :x else :- end), (case x when Y then :y else :- end)]
l = ->(v) {
  case v
  when X then :hit
  else :miss
  end
}
p two(1), two(2), [1, 2].map(&l)
class Mt
  def ===(o) = o != @v
end
p two(1), two(2), [1, 2].map(&l)

class Lp
  def ===(o) = o == 0
end
LM = Lp.new
r = []
3.times do |i|
  r << (case i when LM then :hit else :miss end)
  if i == 0
    class Lp
      def ===(o) = o == 2
    end
  end
end
p r

class Sm
  def self.===(o) = o.is_a?(Integer) && o < 5
end
class Sub < Sm; end
module Md
  def self.===(o) = o == :m
end
def t(v)
  r = []
  r << (case v
        in Sm | Md then :alt
        else :no
        end)
  r << (case v
        in Sm => x then [:cap, x]
        else :no
        end)
  r << (case [v]
        in [Sub] then :sub
        else :no
        end)
  r << (case {k: [[v]]}
        in {k: [[Sm]]} then :deep
        else :no
        end)
  r << (case v
        when Sub, Md then :when
        else :no
        end)
  r << (v in Sm)
  r
end
p t(1), t(9), t(:m)
class Sm
  def self.===(o) = o.is_a?(Integer) && o > 5
end
module Md
  def self.===(o) = o == :n
end
p t(1), t(9), t(:m), t(:n)

# a when listing more than 16 values, and an `in` clause with a guard
class Mq
  def ===(x) = x == 1
end
mq = [Mq.new, 0][0]
p(case 1; when nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, mq then :hit; else :miss; end)
class Kq
  def self.===(x) = x == 1
end
flag = [true, false][0]
p(case 1; in Kq if flag then :k; else :no; end, case 1; in Kq unless !flag then :k; else :no; end)
class Mq
  def ===(x) = x == 2
end
class Kq
  def self.===(x) = x == 2
end
p(case 1; when nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, mq then :hit; else :miss; end)
p(case 2; in Kq if flag then :k; else :no; end)
