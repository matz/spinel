# The captured function and the forwarding method both use the same
# block, with different argument types.
class Source
  def self.read(x = yield(7)) = [self, x]
end
READ = Source.method(:read)

def run(&b)
  p READ.call(&b)
  p READ.to_proc.call(&b)
  p Source.method(:read).call(&(p :take; b))
  p yield([4, 5])
end
seen = []
run { |v| seen << v; [v] }
p seen

def nested
  p Source.method(:read).call { |v| [v, block_given?] }
  p yield(3)
end
nested { |v| v + 1 }

# A runtime-sized splat decides whether the default runs.
vals = [4]
m = Source.method(:read)
p m.call(*vals) { |v| p v }
vals.clear
p m.call(*vals) { |v| p v }

# Keep positional results alive as later defaults allocate, and
# evaluate all omitted defaults in parameter order.
class Source
  def self.collect(x = yield(1), y = yield(2), k: yield(3)) = [x, y, k]
end
c = Source.method(:collect)
p c.call(*vals) { |v| p v; [v] }
p c.call(*vals, *vals) { |v| p v; [v] }

# Supplied keywords are evaluated before positional defaults.
$options = {y: 6}
def change_options
  $options[:y] = 98
  [1]
end
def take(x = change_options, **kw) = [x, kw]
p take(*vals, **$options)
p $options
$options = {y: 7}
p take(**$options)

# Literal keys between spreads stay symbols when the block is staged.
class Source
  def self.options(x = yield(1), y: 2, **kw) = [x, y, kw]
end
h = {y: 6}
g = {z: 9}
p Source.method(:options).call(7, **h, z: 5, **g) { |n| n }
