class Foo; def self.k = "foo k"; end
class Bar < Foo; end
class Outer; def self.helper = "outer"; def self.run
  r = Bar.class_eval { allocate.class }
  p r
end; end
Outer.run
