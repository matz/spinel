# A conversion method called with none of its optional arguments: each
# default it computes stays alive while the later defaults run, even when
# one of them collects. So does the receiver, when a default drops the
# variable that held it.

module Churn
  def self.run
    GC.start
    a = []
    200.times { |i| a << "q#{i}" * 3 }
    a.size - 200
  end
end

class Tn
  def to_int(x = "s0" * 3, y = Churn.run)
    x.size + y
  end
end

class Ts
  def to_str(x = "s0" * 3, y = Churn.run)
    x + y.to_s
  end
end

class Rs
  def to_str(x = "r0" * 3, y = Churn.run, *rest)
    x + y.to_s + rest.size.to_s
  end
end

class Tv
  def initialize(v) = @v = "n" * v
  def to_int(y = ($h.drop; Churn.run))
    @v.size + y
  end
end

class H
  def initialize = @o = nil
  def fill(v) = @o = Tv.new(v)
  def drop = @o = nil
  def go = [1, 2, 3, 4, 5, 6][@o]
end
$h = H.new

3.times do |i|
  $h.fill(i + 2)
  p $h.go
  p [1, 2, 3, 4, 5, 6, 7, 8, 9, 10][Tn.new]
  p "a" + Ts.new
  p "b" + Rs.new
  o = [Ts.new, 1][0]
  p "c" + o
end
