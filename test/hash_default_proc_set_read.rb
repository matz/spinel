# Hash#default_proc returns the Proc given to default_proc=, for a
# Symbol-, Integer- and String-keyed Hash and a Hash subclass instance.

ints = {1 => 2}
lam = ->(h, k) { k * 10 }
ints.default_proc = lam
p ints.default_proc.lambda?
p ints.default_proc.equal?(lam)
p ints[3]

syms = {a: 1}
syms.default_proc = ->(h, k) { k.to_s }
p syms.default_proc.lambda?
p syms[:b]

pr = proc { |h, k| k.to_s * 2 }
syms2 = {a: 1}
syms2.default_proc = pr
p syms2.default_proc.lambda?
p syms2.default_proc.equal?(pr)

class Sub < Hash
  def initialize(src)
    super()
    self.default_proc = src.default_proc
  end
end

s0 = Sub.new({})
s0.default_proc = ->(h, k) { 1 }
p s0.default_proc.lambda?

src = {foo: :bar}
src.default_proc = ->(hash, key) { hash[key] = :baz }
s = Sub.new(src)
p s[:missing]
p s
p s.default_proc.lambda?

blk = Hash.new { |h, k| k }
blk[:a] = 1
p blk.default_proc.lambda?
p blk.default_proc.call({}, :z)
