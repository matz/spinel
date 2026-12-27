# A Proc whose class the program gives a call, to_s or inspect of its own
# runs it held boxed, and in an interpolation.
class Proc
  def call(*a, k: 0, &b) = [:own, a, k, b ? 1 : 0]
  def to_s = "PR"
  def inspect = "PI"
end
class Job
  def call(*a) = [:job, a]
  def go(x) = [:go, x]
end

x = proc { |v| v }
[x, Job.new, Job.new.method(:go)].each { |c| p c.call(4), c.(5) }
mixed = [proc { 2 }, 3]
mixed.each do |c|
  next unless c.is_a?(Proc)
  p c.call, c.call(1, 2), c.call(*[1, 2]), c.call(4, k: 5), c.call { }
  p c[6]
end
begin
  mixed[1].call
rescue NoMethodError => e
  p e.class
end
p x.call(7)

puts "#{x}", "a#{x}b#{mixed[0]}", x.to_s, mixed.map { |e| "#{e}" }
puts [x].join, mixed.join("-"), format("%s", mixed[0])
puts x, mixed[0]
$stdout.print x, "\n"
p x, [x], {a: x}, mixed
puts mixed[0].inspect, x.inspect
c = proc { |a, b| [a, b] }.curry
p c, [c, 1][0].to_s, "#{:a.to_proc}"

# an absent block is nil
def text(&b) = "[#{b}]"
def own(&b) = [b.to_s, b.inspect]
p text, text { }, own, own { }
p "#{nil}", nil.to_s, nil.inspect
