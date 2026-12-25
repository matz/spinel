# A call of a method that a macro undefined or removed raises, and a rescue
# or an ensure around the call runs.
class Module
  def zap(name)
    undef_method(name) if method_defined?(name)
  end

  def drop(*names) = names.each { |name| remove_method(name) }
end

class A
  def x = 1
  def y = send(:x)
  def z = [1].map { |v| x }
end
p A.new.x
class A; zap :x; end
begin; A.new.x; rescue NoMethodError => e; p e.name; end
begin; A.new.y; rescue NoMethodError => e; p e.name; end
begin; A.new.z; rescue NameError => e; p e.name; end
begin; [A.new].each(&:x); rescue NoMethodError => e; p e.name; end
p((A.new.x rescue :rescued))

class B
  def x = 1
  def y = 2
  def go = y
end
class B; drop :x, :y; end
def cleanup
  B.new.x
ensure
  puts "ensure"
end
begin; B.new.go; rescue NameError => e; p e.name; end
begin; cleanup; rescue NoMethodError => e; p e.name; end
