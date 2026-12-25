class B; end
b = B.new
p b.respond_to?(:im)
class B; def im = 1; end
p b.respond_to?(:im)
class J; attr_accessor :a; end
class J; undef_method :a; end
p J.new.respond_to?(:a), J.new.respond_to?(:a=)
