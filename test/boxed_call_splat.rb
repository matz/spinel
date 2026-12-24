# A splat into `call` on a boxed value reaches the program's own `call`,
# whatever count it takes: the count is known only when the splat runs.
class Object
  def call(*a) = "object #{a.inspect}"
end
class K
  def call(x, y) = x - y
end
a = [3, 4]
[Object.new, K.new, proc { |x, y| x * y }, 1, "s", nil, 2.method(:+)].each do |b|
  begin
    p b.call(*a)
  rescue ArgumentError, NoMethodError => e
    puts "#{e.class}: #{e.message}"
  end
end
b = [Object.new, 1][0]
p b.call(1, *a)
p b.call(*[])
p b.call(*nil)
p b.call(*(1..3))
p b.call(*["x", :y])
$n = 0
def list = ($n += 1; [$n])
p b.call(*list)
p $n
k = [K.new, 1][0]
[[9, 2], [1], [1, 2, 3]].each do |args|
  begin
    p k.call(*args)
  rescue ArgumentError => e
    puts e.message
  end
end

# A splat ahead of another argument, beside `&blk`: the Proc still takes it,
# though a `call` of the program's own requires more.
class Four
  def call(a, b, c, d) = "Four"
end
def ahead(q, a, &blk) = q.call(*a, 3, &blk)
p ahead(proc { |x, y, z| [x, y, z] }, [1, 2])
