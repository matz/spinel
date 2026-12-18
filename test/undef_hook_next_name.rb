begin
  class Changes
    def a = 1
    def b = 2
    def self.method_undefined(n)
      remove_method(:b) if n == :a
      nil
    end
    undef a, b
  end
rescue NameError => e
  p e.name
end
module Callbacks
  def restore(name)
    puts name
  end
  alias method_undefined restore
end
begin
  class Hooked
    extend Callbacks
    def a = 1
    undef a, a
  end
rescue NameError => e
  p e.name
end
