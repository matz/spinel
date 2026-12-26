# spinel: reject-subclass: Object#extend is not supported by AOT compilation
# A method-body extend of a module that undefines its own method: the copies of
# the module's methods would keep that method, where CRuby's lookup stops at
# the undef.
module W
  def y; 2; end
  undef_method :y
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
