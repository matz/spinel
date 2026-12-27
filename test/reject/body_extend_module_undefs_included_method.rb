# spinel: reject-subclass: Object#extend is not supported by AOT compilation
# A method-body extend of a module that undefines a method it includes: the
# copies of the module's methods would keep the included method, where CRuby's
# lookup stops at the undef.
module M; def y; 1; end; end
module W; include M; undef_method :y; end
class C
  def self.activate
    extend W
    nil
  end
end
C.activate
begin; p C.y; rescue NoMethodError; puts "undef"; end
