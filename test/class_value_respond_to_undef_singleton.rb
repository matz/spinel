class Foo; class << self; undef_method :new; end; end
k = [Foo, 1][0]
p k.respond_to?(:new), Foo.respond_to?(:new)
