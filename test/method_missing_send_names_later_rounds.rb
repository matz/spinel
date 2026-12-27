# A proxy's method_missing sends each name on by the name it was handed. Names
# reach it as the calls on its receivers are found: some first without a block,
# later with one, and a proxy over a proxy hands a name on twice.
class Proxy
  def initialize(t) = @t = t
  def method_missing(m, *a, **kw, &b)
    if @t.respond_to?(m)
      @t.__send__(m, *a, **kw, &b)
    else
      super
    end
  end
  def respond_to_missing?(m, priv = false) = @t.respond_to?(m, priv)
end
class Box
  def initialize(v) = @v = v
  def val = @v
  def add(x, by: 1) = @v + x * by
  def each_val
    return :noblock unless block_given?
    yield @v
    yield @v + 1
  end
end
def run(xs)
  xs.each do |x|
    p x.val
    p x.add(2)
    p x.add(2, by: 3)
    p x.each_val
    acc = []
    x.each_val { |v| acc << v }
    p acc
    p x.respond_to?(:each_val)
    p x.respond_to?(:nope)
  end
end
items = [Box.new(1), Proxy.new(Box.new(10)), Proxy.new(Proxy.new(Box.new(100)))]
run(items)
q = items[ARGV.size + 2]
p q.add(5, by: 2)
begin
  q.nope
rescue NoMethodError => e
  p e.name
end
