# select, a method of Enumerable and a private function of Kernel, called by a name known at run time with a forwarded
# block: NoMethodError for a class that undefines it, and for one that never had it.
class Gone
  include Enumerable
  def each
    yield 2
    yield 4
  end
  undef_method :select
end
class Kept
  include Enumerable
  def each
    yield 2
    yield 4
  end
end
class Plain; end
def s(t, n, &b) = t.public_send(n, &b)
def w(t, n, &b) = t.__send__(n, &b)
[[4, 3], Gone.new, Kept.new, Plain.new, 5].each do |t|
  p s(t, :select) { |x| x > 3 }
rescue NoMethodError => e
  puts e.message
end
[[4, 3], Gone.new, Kept.new].each do |t|
  p w(t, :select) { |x| x > 3 }
rescue NoMethodError => e
  puts e.message
end
