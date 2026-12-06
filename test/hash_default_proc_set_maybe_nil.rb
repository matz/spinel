h = {}
x = ARGV.empty? ? proc { |_, k| k.to_s * 2 } : nil
h.default_proc = x
p h[:ab]

g = Hash.new { |_, k| k }
n = ARGV.empty? ? nil : proc { 1 }
r = (g.default_proc = n)
p r
p g[:ab]
p g.default_proc

m = Hash.new(5)
v = [proc { |_, k| k.to_s * 2 }, 1].first
m.default_proc = v
p m[:zz]
p m.default_proc.class

bad = [1, proc { 2 }].first
begin
  Hash.new.default_proc = bad
rescue TypeError => e
  puts e.message
end

class H < Hash; end
s = H.new
s.default_proc = x
p s[:cd]

class K < Hash
  def set(y) = (self.default_proc = y)
end
k = K.new
k.set(x)
p k[:ef]
k.set(nil)
p k[:ef]
