# respond_to? of a name every object answers that a class makes private,
# protected or undefined with no def of its own.

class C; private :methods; end
class U; undef_method :methods; end
class D; protected :to_s; end
os = [C.new, 1, U.new]
p os.map { |o| o.respond_to?(:methods) }
sym = :methods
p os.map { |o| o.respond_to?(sym) }
p os.map { |o| o.respond_to?(:methods, true) }
p [D.new, 1].map { |o| o.respond_to?(:to_s) }
p C.new.respond_to?(:methods), U.new.respond_to?(:methods), D.new.respond_to?(:to_s)
p C.new.respond_to?(:methods, true), D.new.respond_to?(:to_s, true)
p((C.new.methods rescue $!.class))
p C.new.send(:methods).class
p((U.new.methods rescue $!.class))
p((D.new.to_s rescue $!.class))

class Base; def foo = 1; end
class Sub < Base; BEFORE = new.respond_to?(:foo); private :foo; AFTER = new.respond_to?(:foo); end
p [Sub::BEFORE, Sub::AFTER]
class S2 < Base; private :methods; AFTER2 = new.respond_to?(:methods); end
p S2::AFTER2

class K; class << self; private; def methods = []; end; end
p K.respond_to?(:methods), K.respond_to?(:methods, true)
p((K.methods rescue $!.class))
