# `C.extend(M) if cond` where C has an extend of its own, made by no `def extend`: the call is that method's.
module M; def tag = :top; end
class A
  class << self
    def other(m) = puts("alias #{m}")
    alias extend other
  end
end
class B
  define_singleton_method(:extend) { |m| puts "define_singleton_method #{m}" }
end
class C
  class << self
    define_method("extend") { |m| puts "define_method #{m}" }
  end
end
A.extend(M) if ARGV.empty?
B.extend(M) if ARGV.empty?
C.extend(M) if ARGV.empty?
p A.respond_to?(:tag), B.respond_to?(:tag), C.respond_to?(:tag)
