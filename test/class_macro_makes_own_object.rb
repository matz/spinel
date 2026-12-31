# A class macro makes an object of the class, keeps it and defines methods from it.
class Color
  attr_reader :name, :num
  def initialize(name, num) = (@name, @num = name, num)
  class << self
    def value(name, num)
      inst = new(name, num)
      (@all ||= []) << inst
      const_set(name.to_s.upcase, inst)
      define_singleton_method(name) { inst }
      define_method("#{name}?") { equal?(inst) }
    end
    def all = @all
  end
  private_class_method :new
  value :red, 2
  value :blue, 1
end
p Color.red.red?, Color.red.blue?, Color::BLUE.equal?(Color.blue), Color.all.map(&:num)

# with no local, in a subclass, in a loop, with keywords
class Base
  attr_reader :v
  def initialize(v, k: 0) = @v = [v, k]
  def self.make(*names)
    names.each { |n| (@all ||= []) << new(n, k: 2); define_method("#{n}?") { n } }
  end
  def self.all = @all
end
class Low < Base
  make :a, :b
end
p Low.all.map(&:class), Low.all.map(&:v), Low.all[0].b?, Base.all

# made whether a method reads it or not
class Loud
  attr_reader :name
  def initialize(name)
    puts "made #{name}"
    @name = name
  end
  def self.value(name)
    made = new(name)
    define_method("#{name}?") { made.name }
    unread = new("#{name}2")
    define_method("#{name}2?") { 2 }
  end
  value :x
  p new(:y).x?, instance_methods(false).sort
end

# initialize raises: no method is defined
class Fails
  def initialize(name) = raise(ArgumentError, "no #{name}")
  def self.value(name)
    inst = new(name)
    define_method("#{name}?") { inst }
  end
  begin
    value :red
  rescue ArgumentError => e
    puts e.message
  end
  p method_defined?(:red?)
end
