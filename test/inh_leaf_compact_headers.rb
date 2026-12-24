module X; end
module Y; end
class YBase; end
class Y::Foo < YBase; end
class X::Foo
  def self.inherited(s); puts "X hook #{s}"; end
end
class S < Y::Foo; end
class YBase
  def self.inherited(s); puts "YBase hook #{s}"; end
end
class T < Y::Foo; end
puts "done"
