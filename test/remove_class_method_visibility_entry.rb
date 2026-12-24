# private on an inherited class method gives the class an entry of its own, which remove_method takes away.
class C
  def self.x = 1
  def self.y = 2
end
class F < C; class << self; private :x; end; end
begin; F.x; rescue NoMethodError => e; puts e.message; end
class F; class << self; remove_method :x; end; end
p F.x, F.respond_to?(:x)

# removed once, there is no entry left
begin
  class F; class << self; remove_method :x; end; end
rescue NameError => e
  puts e.message
end

# a word that changes nothing makes no entry
class G < C; public_class_method :y; end
begin
  class G; class << self; remove_method :y; end; end
rescue NameError => e
  puts e.message
end
p G.y

# over a method of a module, and set again after the removal
module M; def z = 3; end
class H
  extend M
  class << self
    private :z
    remove_method :z
  end
end
p H.z
class H; private_class_method :z; end
begin; H.z; rescue NoMethodError => e; puts e.message; end
