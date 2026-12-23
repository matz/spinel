# Marshal keeps the flag of Hash.ruby2_keywords_hash, as the ivar :K
def copy(v) = Marshal.load(Marshal.dump(v))
def target(a = nil, k: 0, **rest) = [a, k, rest]

h = Hash.ruby2_keywords_hash({k: 9})
m = copy(h)
p Hash.ruby2_keywords_hash?(m), m
p target(*[1, m])
p Marshal.dump(h)

d = Hash.new(3)
d[:k] = 1
m = copy(Hash.ruby2_keywords_hash(d))
p Hash.ruby2_keywords_hash?(m), m[:other]

plain = {k: 9}
p Hash.ruby2_keywords_hash?(copy(plain)), Marshal.dump(plain)

a, b = copy([h, h])
p a.equal?(b), Hash.ruby2_keywords_hash?(b)
p Hash.ruby2_keywords_hash?(Marshal.load("\x04\bI{\x06:\x06ki\x0E\x06:\x06KT"))
# an instance of a subclass of Hash: `I` ahead of `C`, and it loads back
class Hs < Hash; end
def flagged_sub(iv)
  h = Hs.new
  h[:k] = 1
  f = Hash.ruby2_keywords_hash(h)
  f.instance_variable_set(:@a, 2) if iv
  f
end
[false, true].each do |iv|
  d = Marshal.dump(flagged_sub(iv))
  l = Marshal.load(d)
  p d, l.class, l, Hash.ruby2_keywords_hash?(l), l.instance_variable_get(:@a)
end
