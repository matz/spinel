# spinel: reject-unsupported: which reads self, called on another receiver than main
# A public top-level def is Object's method, which CRuby runs on any receiver
# with that receiver as self. Spinel lowers a top-level def with main's self,
# so a call of one that reads self (an instance variable here) on another
# receiver is refused; it raised NoMethodError where CRuby answers nil.
public def get_foo
  @foo
end
p String.new.get_foo
