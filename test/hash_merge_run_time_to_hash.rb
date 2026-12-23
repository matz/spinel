# Hash#merge of an object whose to_hash gives its Hash only at run time.
class MM
  def method_missing(n, *a) = n == :to_hash ? {mm: 1} : super
  def respond_to_missing?(n, p = false) = n == :to_hash || super
end
class TH; def to_hash = {th: 1}; end
class T2; def to_hash = ARGV.size > 5 ? nil : {x: 3, k: 2}; end
p({a: 1}.merge(MM.new))
p({a: 1}.merge(TH.new))
h = {a: 2}
p h.merge(T2.new), h
m = {a: 1}
m.merge!(MM.new)
p m, MM.new.respond_to?(:to_hash)
