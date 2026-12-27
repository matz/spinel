# spinel: reject-subclass: Object#extend is not supported by AOT compilation
# A method-body extend of a module whose included module undefines a method of
# a module it includes in turn: CRuby's lookup stops at that undef.
module M
  def y; 1; end
end

module V
  include M
  undef_method :y
end

module W
  include V
end

class C
  def self.activate
    extend W
    nil
  end
end

C.activate
begin
  p C.y
rescue NoMethodError
  puts "undef"
end
