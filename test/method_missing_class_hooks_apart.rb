# two hooks of their own: one there at each call, one not
def go(k) = k.zork(1)
def try(k)
  go(k)
rescue NoMethodError => e
  "none: #{e.message}"
end
class A
  def self.method_missing(n, *a) = "A #{n} #{a}"
end
class A2 < A; end
puts try(A), try(A2)
class B
  puts try(self)
  puts try(A2)
  def self.method_missing(n, *a) = "B #{n} #{a}"
end
class B2 < B; end
class Inst
  def method_missing(n, *a) = "inst #{n} #{a}"
end
def last(k) = k.zork(2)
[A, A2, B, B2, Inst.new].each { |k| puts try(k), last(k) }
