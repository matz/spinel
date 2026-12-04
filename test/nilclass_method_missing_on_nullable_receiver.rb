# A NilClass#method_missing of the program's is reached from a receiver
# typed as one class that may be nil: an Integer Array's element, a Hash's
# value, a local that holds nil or a String or an object. A super from the
# hook names nil as CRuby's message does.
class NilClass
  def method_missing(n, *a)
    return [:nil_mm, n, a] unless n.to_s.start_with?("other")
    super
  end
end

a = [1, 2]
p a[5].foo
p a[0].succ
h = {a: "s"}
p h[:b].bar
p h[:a].upcase
s = nil
s = "x" if ARGV.size > 99
p s.foo(2)
def maybe(i) = i > 0 ? "s" : nil
p maybe(0).foo(2)
p maybe(1).upcase
class Foo; def x = 1; end
f = nil
f = Foo.new if ARGV.size > 99
p f.y
p nil.zork
p [nil, 1][0].zork(1)
begin
  nil.other
rescue NoMethodError => e
  p e.message
end
begin
  [nil, 1][0].other2
rescue NoMethodError => e
  p e.message
end
begin
  a[3].other3(1)
rescue NoMethodError => e
  p [e.message, e.name]
end
begin
  a[0].zork
rescue NoMethodError => e
  p e.message
end
