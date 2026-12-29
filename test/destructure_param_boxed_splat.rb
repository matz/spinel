# `o.m(*list)` on a boxed receiver, where one class's `m` takes a list
# apart in its parameters, `def m((a, b))`: the pattern is one positional
# of the program's, which the splat fills as it fills a named one.
class A
  def put((x, y)) = "A #{x.inspect} #{y.inspect}"
  def two(a, (b, c), d = 9) = "A2 #{a} #{b.inspect} #{c.inspect} #{d}"
  def rest((a, b), *r) = "A3 #{a.inspect} #{b.inspect} #{r.inspect}"
  def nest(((a, b), c)) = "A4 #{a.inspect} #{b.inspect} #{c.inspect}"
  def kw((a, b), k: 1) = "A5 #{a.inspect} #{b.inspect} #{k}"
  def blk((a, b)) = "A6 #{yield(a, b)}"
  def loc=((f, l))
    @f = f
    @l = l
  end
  def show = "#{@f.inspect}:#{@l.inspect}"
end

class B
  def put(v) = "B #{v.inspect}"
  def two(a, b, d = 9) = "B2 #{a} #{b.inspect} #{d}"
  def rest(a, *r) = "B3 #{a.inspect} #{r.inspect}"
  def nest(v) = "B4 #{v.inspect}"
  def kw(a, k: 1) = "B5 #{a.inspect} #{k}"
  def blk(a) = "B6 #{yield(a, 0)}"
  def loc=(v)
    @v = v
  end
  def show = @v.inspect
end

def pick(n) = n == 0 ? A.new : B.new

def try
  yield
rescue ArgumentError, NoMethodError, TypeError => e
  "#{e.class}: #{e.message}"
end

[0, 1].each do |n|
  o = pick(n)
  puts try { o.put(*[[1, 2]]) }
  puts try { o.put(*[[1]]) }
  puts try { o.put(*[7]) }
  puts try { o.put(*["s"]) }
  puts try { o.put(*[nil]) }
  puts try { o.put(*[]) }
  puts try { o.put(*[[1, 2], 3]) }
  puts try { o.two(*[1, [2, 3]]) }
  puts try { o.two(*[1, [2, 3], 4]) }
  puts try { o.two(0, *[[2, 3]]) }
  puts try { o.rest(*[[1, 2], 3, 4]) }
  puts try { o.rest(*[[1, 2]]) }
  puts try { o.nest(*[[[1, 2], 3]]) }
  puts try { o.kw(*[[1, 2]], k: 5) }
  puts try { o.kw(*[[1, 2]]) }
  puts try { o.blk(*[[3, 4]]) { |a, b| a.to_i + b.to_i } }
  args = [["f.rb", 12]]
  puts try { o.public_send(:put, *args) }
  puts try { o.send(:put, *args) }
  name = n == 0 ? :put : "put"
  puts try { o.public_send(name, *args) }
  o.loc = ["f.rb", 12]
  puts o.show
  puts try { o.public_send(:loc=, *args); o.show }
  f = :put.to_proc
  puts try { f.call(o, *args) }
end
