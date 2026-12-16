# undef_method :method_missing in a class body, also with a rescue modifier
# (every class has BasicObject's, so the undef always finds it): after it a
# call no method answers raises NoMethodError naming the call, not the hook
# a superclass defines, and the superclass and its other subclasses keep it.

class B
  def method_missing(n, *a)
    puts "B mm #{n}"
    n == :v ? 7 : super
  end
end
class C2 < B; end
c = C2.new
p(c.v ||= 1)
cnt = 0
p(c.w ||= (cnt += 1)) rescue p [$!.class, cnt]
class E < B; undef_method :method_missing rescue nil; end
p(E.new.v ||= 2) rescue p $!.class
p(E.new.v) rescue p [$!.class, $!.message]
p B.new.v
class G < B
  undef_method :method_missing
  def w = :own
end
g = G.new
p g.w
p((g.v rescue [$!.class, $!.message]))
p((g.respond_to?(:v)))
class H < B; end
p H.new.v
