def counter(initial)
  current = initial
  [-> { current }, ->(amount) { current += amount }]
end

read, add = counter(10)
other, change = counter(20)
3.times do |i|
  p add.call(i), change.call(-i)
  GC.start
  p read.call, other.call
end

def capture
  x = 3
  x += (reader = -> { x }; GC.start; 4)
  reader.call
end

p capture
a = "outer"
p [1, 2].map { |a| [a, [3].map { |b| a + b }] }, a
def update
  x = nil
  2.times do
    x ||= "a"
    x &&= x + "b"
  end
  x
end
p update
