# A call on a bare new in a class method, beside other classes that define the
# name again: it runs the version of the class self is.
class A
  def e = 1
  def self.f = new.e
  def self.g = self.new.e
  def self.h = [1].map { new.e }
end
class B < A; def e = 2; end
C = Class.new(A) { def e = 3 }
p A.f, B.f, C.f, A.g, B.g, C.g, A.h, B.h, C.h
class A; define_method(:e) { 10 }; end
p A.f, B.f, C.f, A.g, B.g, C.g, A.h, B.h, C.h
class B; define_method(:e) { 20 }; end
class C; define_method(:e) { [30, super()] }; end
p A.f, B.f, C.f, A.g, B.g, C.g, A.h, B.h, C.h
class Other
  def e = :other
end
class D
  def e = 1
  def self.f = new.e
  def self.new(*) = Other.new
end
p D.f
class Other; define_method(:e) { :other2 }; end
class D; define_method(:e) { 10 }; end
p D.f
class S
  def e = 1
  def self.f = new.e
end
class T < S
  def self.new = Other.new
end
p S.f, T.f
class S; define_method(:e) { 11 }; end
class Other; define_method(:e) { :other3 }; end
p S.f, T.f
