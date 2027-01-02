# the name of module_function as a symbol changes nothing for the other declarations of a body with a rescue
class C
  attr_writer :a
  def go = [a, b]
  begin
    private
    attr_reader :a
    def b = 2
    alias_method :bb, :b
  rescue ArgumentError
  end
end
c = C.new
c.a = 1
p c.go, :module_function
begin
  c.a
rescue NoMethodError => e
  puts e.message
end
module Own
  begin
    public
    def self.k = 1
    attr_reader :z
    def y = 3
  rescue ArgumentError
  end
end
class UsesOwn; include Own; end
p UsesOwn.new.z, UsesOwn.new.y
