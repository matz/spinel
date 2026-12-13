# A class that prepends Comparable or Enumerable is one: case/when, ===,
# is_a? and kind_of?. An exception class that includes or prepends one is
# one too.

class C1; prepend Comparable; end
class C2; include Comparable; end
class C3; prepend Enumerable; end
class C4 < C1; end
class E1 < StandardError; prepend Comparable; end
class E2 < StandardError; include Comparable; end
class E3 < StandardError; prepend Enumerable; end
class E4 < E3; end

def kind(x)
  [(case x; when Comparable then :cmp; when Enumerable then :enum; else :none end),
   Comparable === x, x.is_a?(Comparable), x.kind_of?(Enumerable), Enumerable === x]
end

[C1, C2, C3, C4].each { |k| p [k, kind(k.new)] }
p [C1.new, C3.new, 3, "s"].map { |x| kind(x) }
[E1, E2, E3, E4].each do |k|
  begin
    raise k
  rescue => e
    p [k, kind(e), (case e; when Comparable then :cmp; when Enumerable then :enum; else :none end), Comparable === e, e.is_a?(Enumerable)]
  end
end
p [E1.new, E3.new, ArgumentError.new].map { |x| kind(x) }
