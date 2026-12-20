# In a class body inside a lambda, a def under an if or unless takes the
# visibility the body has where it stands, as a plain def does.
l = -> { class SecL; private; def p1 = :priv if ARGV.size < 100; end; nil }
l.call
p((SecL.new.p1 rescue $!.class))

m = -> { class SecM; [(private)]; unless ARGV.any? then def p1 = :priv end; end; nil }
m.call
p((SecM.new.p1 rescue $!.class))

n = lambda do
  class SecN
    private
    if ARGV.empty?
      def p1 = :a
    else
      def p1 = :b
    end
    public
    def p2 = :pub if ARGV.size < 100
    def p3 = :plain
  end
end
n.call
p((SecN.new.p1 rescue $!.class))
p SecN.new.p2, SecN.new.p3
p SecN.private_method_defined?(:p1), SecN.public_method_defined?(:p2)
