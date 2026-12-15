# An attr reader called through a poly receiver with nothing but spread
# arguments (a splat, `**`, or both, as a delegator forwards them) reads
# its ivar when they are empty and raises ArgumentError when they are not.
class T
  attr_accessor :size, :bar
  def initialize
    @size = 3
    @bar = "b"
  end
end

class U
  def bar = 9
end

o = [T.new, 1][0]
u = [T.new, U.new][1]
args = []
kw = {}
p o.__send__(:size, *args)
p o.__send__(:size, *args, **{})
p o.send(:size, *args, **kw)
p o.public_send(:bar, *args, **kw)
p o.size(*args, **{})
p o.bar(*args)
p o.bar(**kw)
p u.bar(*args, **kw)

class D
  def initialize(t) = (@t = t)
  def size(*args, **kw, &block) = @t.__send__(:size, *args, **kw, &block)
end
p D.new(o).size

begin
  one = [1]
  o.__send__(:size, *one, **{})
rescue ArgumentError => e
  puts e.message
end
begin
  o.bar(*args, **{ k: 1 })
rescue ArgumentError => e
  puts e.message
end
begin
  o.bar(**{ k: 1 })
rescue ArgumentError => e
  puts e.message
end
begin
  o.bar(1)
rescue ArgumentError => e
  puts e.message
end
begin
  o.bar(1, *args)
rescue ArgumentError => e
  puts e.message
end
begin
  o.bar(*args, *[4, 5], **kw)
rescue ArgumentError => e
  puts e.message
end
p o.bar(*args, *args, **kw) { 1 }
