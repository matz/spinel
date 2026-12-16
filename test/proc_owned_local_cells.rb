# The closures returned from one call share x with each other only.
count = 0
factory = proc do |n|
  x = [n]
  count += 1
  [-> { x }, -> { x = [x.first + 1] }]
end
read, bump = factory.call(4)
other, bump_other = factory.call(8)
GC.start
p read.call, other.call
bump.call
p read.call, other.call, count

make = lambda { |n| local = n; -> { local } }
a = make.call(10)
b = make.call(20)
p a.call, b.call

v = 99
make_proc = Proc.new { |n; v| v = n; -> { v } }
c = make_proc.call(3)
d = make_proc.call(7)
p c.call, d.call, v
