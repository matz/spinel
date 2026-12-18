module W
  include Enumerable
end
begin
  class C
    prepend W
    def self.method_undefined(name)
      p name
    end
    undef reduce, reduce
  end
  p :ok
rescue NameError => e
  p e.name
end

begin
  class Restored
    def f = 1
    def self.method_undefined(n)
      p n
      define_method(:f) { 2 }
    end
    undef f, f
  end
  p :ok
rescue NameError => e
  p e.name
end
