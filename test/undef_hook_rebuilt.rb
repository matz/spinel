# The unrelated nested class defines initialize_copy, so the load record
# is rebuilt after the walk. The first hook can still call the next name.
class Ordered
  def first = 1
  def second = 2
  def read
    p second
  rescue NameError => e
    p e.name
  end
  def self.method_undefined(name)
    p name
    Ordered.new.read
  end
end
Ordered.new.read
class Ordered
  undef first, second
end
Ordered.new.read

held = [(class Other; def initialize_copy(other); end; end; 0)]
