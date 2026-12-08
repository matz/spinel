# `new` with a block on a Class value that is a Hash subclass at run time
# makes the block the default proc, as Hash.new { } does.

class Sub < Hash; end
class Other < Hash
  def other? = true
end

def build(k) = k.new { |h, key| h[key] = key.to_s * 2 }

x = build(Sub)
x[1] = "one"
p x[:ab], x[2], x.class, x
y = build(Hash)
p y[:cd], y.class

ks = [Other, Sub]
o = ks[0].new { |h, key| "default #{key}" }
o[:a] = 1
p o[:a], o[:zz], o.class, o.other?, o.size

class ASub < Array; end
a = [ASub].first.new { |i| i }
p a, a.class

