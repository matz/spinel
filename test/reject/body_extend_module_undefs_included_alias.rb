# spinel: reject-subclass: Object#extend is not supported by AOT compilation
# A method-body extend of a module that undefines a name an included module
# makes with an alias: CRuby's lookup stops at the undef.
module M
  def x; 1; end
  alias_method :y, :x
end

module W
  include M
  undef_method :y
end

class C
  def self.activate
    extend W
    nil
  end
end

C.activate
p C.x
begin
  p C.y
rescue NoMethodError
  puts "undef"
end
