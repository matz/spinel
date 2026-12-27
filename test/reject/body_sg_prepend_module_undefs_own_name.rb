# spinel: reject-subclass: an include or prepend in a `class << self` inside a method
# A singleton prepend in a class method of a module that undefines a name the
# class also defines as a class method: the prepended module comes ahead of the
# class's own method, so CRuby's lookup stops at the undef. The copies of the
# module's methods would answer instead.
module M; def y; 1; end; end
module W; include M; undef_method :y; end

class C
  def self.y; 2; end
  def self.activate
    class << self; prepend W; end
    nil
  end
end

C.activate
begin
  p C.y
rescue NoMethodError
  puts "undef"
end
