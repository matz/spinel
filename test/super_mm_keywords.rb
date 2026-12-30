# A bare super that no method above answers hands a method's keywords to method_missing: the rest's first, then the named
class Top
  def self.method_missing(n, *a, **k) = [:top, n, a, k]
  def method_missing(n, *a, &b) = [:itop, n, a, b&.call]
end
class A < Top
  def self.kw(a, k: 1) = super
  def self.kr(k:, **o) = super
  def self.or(**o) = super
  def self.ch(a, k: 1)
    a += 1
    k = k * 2
    super
  end
  def self.ex(a, k: 1) = super(a, z: k)
  def kw(a, k: 1) = super
  def kr(a = 5, *r, k: 2, **o) = super
  def or(**o) = super
  def bl(k: 1) = super
  def in(k: 1) = [1, 2].map { |x| super }
end
class B < A
  def self.method_missing(n, *a) = [:b, n, a]
end
p A.kw(1, k: 3), A.kw(1), A.kr(k: 1), A.kr(k: 1, z: 2), A.or, A.or(q: 1), A.ch(1, k: 4), A.ex(1, k: 2)
p B.kw(1, k: 3), B.or, B.or(q: 1)
a = A.new
p a.kw(1, k: 3), a.kr(k: 1), a.kr(1, 2, 3, k: 1, z: 2), a.or, a.or(q: 1), a.bl { 7 }, a.bl(k: 5), a.in(k: 3)
