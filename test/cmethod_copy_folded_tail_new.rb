# Copies of an inherited class method that ends in a bare `new`: each
# copy builds its own class, which the original builds by the receiving
# class, so a copy folds into the original and answers its class's object.
class Model
  attr_reader :name
  def initialize(name)
    @name = name
  end
  def self.tag = "model"
  def self.build(name) = new("#{tag}:#{name}")
  def self.blank
    n = 0
    new("blank#{n}")
  end
  def kind = "model"
end

class Car < Model
  def kind = "car"
end

class Truck < Car
  def initialize(name)
    super(name.upcase)
    @wheels = 6
  end
  def wheels = @wheels
  def kind = "truck"
end

class Bike < Model
  def self.tag = "bike"
  def kind = "bike"
end

class Hidden < Model
  private_class_method :new
end

[Model, Car, Truck, Bike, Hidden].each do |k|
  o = k.build("x")
  p [o.class, o.name, o.kind]
  b = k.blank
  p [b.class, b.name]
end
t = Truck.build("big")
p t.wheels, t.name
p Car.build("c").kind, Bike.blank.kind
begin
  Hidden.new("h")
rescue NoMethodError => e
  p e.message
end
