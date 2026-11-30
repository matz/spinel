# A respond_to? of a name only the run knows, behind a class body's include
# that may not run: the copies' cells answer, for the class and its
# subclasses, boxed or not.
module M; def hi = :m; end
class K
  include M if ARGV.size > 3
end
class J
  include M if ARGV.empty?
end
class A < K; end
class B < J; end
nm = ARGV.size > 8 ? :zz : :hi
p K.new.respond_to?(nm), A.new.respond_to?(nm), J.new.respond_to?(nm), B.new.respond_to?(nm)
p [K.new, A.new, J.new, B.new].map { |o| o.respond_to?(nm) }
p [A.new, B.new].map { |o| o.respond_to?(nm, true) }
p K.new.respond_to?(:hi), B.new.respond_to?(:hi)
