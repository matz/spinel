# each and each_pair called on self in a Struct's class run the method that a
# class below it defines, for an object of that class.
class S < Struct.new(:a, :b)
  def go = each { |*v| p v }
  def pairs = self.each_pair { |*v| p v }
  def total
    t = 0
    each { |v| t += v }
    t
  end
  def first_big = each { |v| return v if v > 1 }
  def twice; yield a; yield b; end
  def run_twice = twice { |v| p v }
end

class Own < S
  def each; yield 9; self; end
  def each_pair; yield :z, 26; end
  def twice; yield 5; end
end

class Plain < S; end

class More < Own
  def each; yield 10; yield 0; end
end

[S.new(1, 2), Own.new(1, 2), Plain.new(3, 4), More.new(1, 2)].each do |s|
  puts "-- #{s.class}"
  s.go
  s.pairs
  p s.total
  x = s.first_big
  p x.is_a?(S) ? x.class : x
  s.run_twice
  s.each { |v| p v }
end
s = Own.new(1, 2)
s.go
s.each_pair { |*v| p v }
S.new(5, 6).go

T = Struct.new(:a) do
  def go = each { |v| p v }
end
class T2 < T
  def each; yield 8; end
end
T.new(1).go
T2.new(1).go
