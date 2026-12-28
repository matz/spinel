# A Time subclass with no initialize of its own, built through a class value.
class T < Time; end

class U < T
  def hi = year
end

class V < Time
  def initialize(y) = super(y, 2)
end

[Time, T, U, V].each { |k| t = k.new(2000); p t.class, t.year, t.month }
[Time, T].each { |k| t = k.new(2000, 1, 2, 3, 4, 5, "+09:00"); p t.class, t.day, t.utc_offset }
[Time, T].each { |k| t = k.new(2000, in: "+00:00"); p t.class, t.utc_offset }
[Time, T, U].each { |k| p k.new.class, (Time.now - k.new).abs < 60 }

def make(k, *a) = k.new(*a)
p make(U, 1999).hi, make(T, 2000, 1, 2).day, make(T).year > 2000
[Time, T].each do |k|
  k.new(1, 2, 3, 4, 5, 6, 7, 8)
rescue ArgumentError => e
  puts e.message
end
k = [T, 1][0]
p k.new(2000, 1, 2) == Time.new(2000, 1, 2)
