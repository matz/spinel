# A new that a class above made protected may be called from any class under that one.
class A
  class << self; protected :new; end
end
class C < A; end
class B < A
  def self.make = C.new
  def self.all = [A, B, C].map { |k| k.new.class }
end
class D
  def self.make = C.new
end
p B.make.class, B.all
begin; D.make; rescue NoMethodError => e; puts e.message; end
class A3; end
class C3 < A3; end
class B3 < A3; def self.make = C3.new; end
p B3.make.class
class A3; class << self; protected :new; end; end
p B3.make.class
begin; C3.new; rescue NoMethodError => e; puts e.message; end
p B3.make.class
class A4; end
class C4 < A4; end
class B4 < A4; def self.make = C4.new; end
class C4; class << self; protected :new; end; end
begin; B4.make; rescue NoMethodError => e; puts e.message; end
