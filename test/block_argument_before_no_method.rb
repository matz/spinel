# A block argument of more than one type is checked ahead of a call that only raises, and the call stays a raise in the
# place it stands in, beside a method_missing's answer.
class Any
  def method_missing(n, *a, &b) = [n, a, b ? b.call(7) : nil]
end
h = [proc { |x| x }, 1][0]

["ab", Any.new].each do |r|
  p((r.to_hash(&h) rescue $!.class))
  %i[to_ary to_hash].each { |n| p((r.send(n, &h) rescue $!.class)) }
end
