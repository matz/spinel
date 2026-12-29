# A call that runs in the class body, before the class has its hook, raises
# NameError: in the value of a global, in the condition ahead of the hook, and
# after another method of a like name. So does one ahead of the class itself.
class Object
  def h = (zzz rescue puts("#{$!.class}: #{$!.message}"))
end
Object.new.h
3.h
class A
  $__probe = h
  def self.method_missing(n, *a) = puts("A #{n}")
end
class B
  if h
    def self.method_missing(n, *a) = puts("B #{n}")
  else
    def self.method_missing(n, *a) = puts("B else #{n}")
  end
end
class C
  if ARGV.size > 5 && ENV["HOME"]
    def self.method_missing(n, *a) = puts("C #{n}")
  else
    def self.method_missing(n, *a) = puts("C else #{n}")
  end
end
C.h
class D
  if ARGV.size < 9
    def self.before_method_missing(n) = 1
  else
    def self.before_method_missing(n) = 2
  end
  h
  def self.method_missing(n, *a) = puts("D #{n}")
end
