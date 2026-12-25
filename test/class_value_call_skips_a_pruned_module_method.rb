# A call on a class value has no arm for a module whose singleton method no
# value of the program reaches, and whose C function is therefore not emitted.
module W
  def self.tag = :w
end

class C
  include W
end

module T
  module Widget
    def self.kind = :t
  end
end

class D
  include T::Widget
end

def kind(k) = k.respond_to?(:kind) ? k.kind : k.name

def tag(k)
  k.tag
rescue NoMethodError => e
  e.message
end

p kind(D)
p kind(Integer)
p tag(C)
