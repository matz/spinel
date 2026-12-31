# A copy of an instance of a Hash subclass takes the entries as they are stored: two keys that became equal stay two
class Sub < Hash; end
class First < Hash
  def initialize(x)
    self[:first] = x
    super(7)
  end
end
class Key
  attr_accessor :n
  def initialize(n) = @n = n
  def hash = ($asked += 1; @n.hash)
  def eql?(o) = @n == o.n
end
def last(*args) = args.last
def keywords(**k) = k
ruby2_keywords def pass(*args) = last(*args)
class Base; def m(*, **k) = [k.class, k]; end
class Over < Base; ruby2_keywords def m(*a) = super; end

a = [1]
b = [2]
h = Sub.new
h[a] = :a
h[b] = :b
b[0] = 1
[h.dup, h.clone, h.merge({ 3 => 4 }), h.compact, keywords(**h), pass(**h), last(*[Hash.ruby2_keywords_hash(h)])].each do |c|
  p c.class, c, c.values, c[[1]]
end
p Over.new.m(**h)
c = h.dup
c[[9]] = 9
c.delete([1])
p c, h, c.rehash

$asked = 0
keys = [Key.new(1), Key.new(2)]
h = Sub.new
keys.each { h[_1] = _1.n }
$asked = 0
c = h.dup
p $asked, c.values, c[keys[1]], c[Key.new(1)]

h = Sub.new { |hash, k| hash[k] = k * 2 }
40.times { |i| h[i] = i }
35.times { |i| h.delete(i) }
c = h.dup
p c, c[50], c.size, h.size
s = +"x"
i = Sub.new.compare_by_identity
i[s] = 1
i[+"x"] = 2
p i.dup, i.dup[s], i.dup.compare_by_identity?
f = First.new(1)
p f, f[:none], f.dup, f.dup[:none], Sub.new.dup
