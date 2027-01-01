# `helpers do def format ... end end`: a def of a name the core answers, in a block a class method hands to
# class_eval, is the class's from where the call runs.
class Base0
  def self.helpers(&block)
    class_eval(&block) if block
  end
end
class App0 < Base0
  p instance_methods(false)
  x = new
  a = (x.format rescue $!.class)
  helpers do
    def format(*a) = :mine
  end
  p instance_methods(false), a == :mine, x.format
end
class App20 < Base0
  helpers { def other = 1 } 
end
p App20.new.respond_to?(:format)

class Base1
  def self.helpers(&block)
    class_eval(&block) if block
  end
end
class App1 < Base1
  p instance_methods(false)
  x = new
  a = (x.open rescue $!.class)
  helpers do
    def open(*a) = :mine
  end
  p instance_methods(false), a == :mine, x.open
end
class App21 < Base1
  helpers { def other = 1 } 
end
p App21.new.respond_to?(:open)

class Base2
  def self.helpers(&block)
    class_eval(&block) if block
  end
end
class App22 < Base2
  p instance_methods(false)
  x = new
  a = (x.then rescue $!.class)
  helpers do
    def then(*a) = :mine
  end
  p instance_methods(false), a == :mine, x.then
end
class App22 < Base2
  helpers { def other = 1 } 
end
p App22.new.respond_to?(:then)

class Base3
  def self.helpers(&block)
    class_eval(&block) if block
  end
end
class App3 < Base3
  p instance_methods(false)
  x = new
  a = (x.to_s rescue $!.class)
  helpers do
    def to_s(*a) = :mine
  end
  p instance_methods(false), a == :mine, x.to_s
end
class App23 < Base3
  helpers { def other = 1 } 
end
p App23.new.respond_to?(:to_s)

class Base4
  def self.helpers(&block)
    class_eval(&block) if block
  end
end
class App4 < Base4
  p instance_methods(false)
  x = new
  a = (x.map rescue $!.class)
  helpers do
    def map(*a) = :mine
  end
  p instance_methods(false), a == :mine, x.map
end
class App24 < Base4
  helpers { def other = 1 } 
end
p App24.new.respond_to?(:map)

class Base5
  def self.helpers(&block)
    class_eval(&block) if block
  end
end
class App5 < Base5
  p instance_methods(false)
  x = new
  a = (x.puts rescue $!.class)
  helpers do
    def puts(*a) = :mine
  end
  p instance_methods(false), a == :mine, x.puts
end
class App25 < Base5
  helpers { def other = 1 } 
end
p App25.new.respond_to?(:puts)

class Base6
  def self.helpers(&block)
    class_eval(&block) if block
  end
end
class App6 < Base6
  p instance_methods(false)
  x = new
  a = (x.name rescue $!.class)
  helpers do
    def name(*a) = :mine
  end
  p instance_methods(false), a == :mine, x.name
end
class App26 < Base6
  helpers { def other = 1 } 
end
p App26.new.respond_to?(:name)
