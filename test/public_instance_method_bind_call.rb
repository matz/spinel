class Paint
  def color(x) = [:paint, x]
  protected def tint = :tint
  private def hidden = :hidden
end

class Brush < Paint
  def color(x) = [:brush, x]
end

b = Brush.new
m = Paint.public_instance_method(:color)
p m.owner, m.name, m.bind_call(b, "blue")
p [Brush.public_instance_method("color")].first.bind_call(b, 7)
begin
  Paint.public_instance_method(:hidden).bind_call((puts :unexpected; b))
rescue NameError => e
  p e.class, e.message, e.name, e.receiver
end
begin
  t = Brush.public_instance_method(:tint)
  p t.bind_call(b)
rescue NameError => e
  p e.class, e.message, e.name, e.receiver
end
p Paint.instance_method(:hidden).bind_call(b)

class OwnLookup
  def self.public_instance_method(n) = [:own, n]
  def color = :red
end
p OwnLookup.public_instance_method(:color)

begin
  class FineBrush < Paint
    private :color
  end
  p FineBrush.public_instance_method(:color).dup.bind_call(FineBrush.new, "grey")
rescue NameError => e
  p e.message, e.receiver
end

module Pigment
  private def tone = :unused
end
begin
  p Pigment.public_instance_method(:tone).name
rescue NameError => e
  p e.message
end

begin
  class DryBrush < Paint
    private def color(x) = x
  end
  p DryBrush.public_instance_method(:color).super_method.bind_call((puts :unexpected; DryBrush.new), "tan")
rescue NameError => e
  p e.name, e.receiver
end

class RemovedLookup
  class << self
    undef_method :public_instance_method
  end
  def color = :red
end
begin
  p RemovedLookup.public_instance_method(:color).bind_call(RemovedLookup.new)
rescue NoMethodError => e
  p e.name
end

class PrivateLookup
  class << self
    private :instance_method
  end
  def color = :yellow
end
paint = PrivateLookup.public_instance_method(:color)
p paint.bind_call(PrivateLookup.new)

p Paint.public_instance_method(:color, &(puts :effect; nil)).bind_call(b, "pink")
begin
  Paint.public_instance_method(:hidden, &(puts :before_error; nil))
rescue NameError => e
  p [e, 1][0].receiver
end

module Shared
  def f = :module_function
  module_function :f
end
begin
  p Shared.public_instance_method(:f).name
rescue NameError => e
  p e.message
end
