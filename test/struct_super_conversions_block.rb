# spinel: not-cruby -- a block can reach Struct#to_h through the bare super, so the member conversion is not taken and the super raises NoMethodError as before, where CRuby answers {x: 2}; what matters is that the block is never dropped for a wrong answer
# A subclass's to_h passes a block to super; the parent's bare super hands it
# on to Struct#to_h. Spinel does not take the member conversion for a to_h
# whose super a block can reach.
class S < Struct.new(:x)
  def to_h
    super
  end
end

class T < S
  def to_h
    super { |k, v| [k, v + 1] }
  end
end

begin
  p T.new(1).to_h
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
end

# A block given to the Struct's own to_h reaches Struct#to_h the same way.
U = Struct.new(:x) do
  def to_h
    super
  end
end

begin
  p U.new(1).to_h { |k, v| [k, v + 1] }
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
end

# A block can also reach a program to_h by another way of calling it: a
# Method of it, a send, an UnboundMethod bound to the object, an alias.
V = Struct.new(:x) do
  def to_h
    super
  end
end

class V
  alias via_alias to_h
end

calls = [
  -> { V.new(1).method(:to_h).call { |k, v| [k, v + 1] } },
  -> { V.new(1).send(:to_h) { |k, v| [k, v + 1] } },
  -> { V.instance_method(:to_h).bind_call(V.new(1)) { |k, v| [k, v + 1] } },
  -> { V.new(1).via_alias { |k, v| [k, v + 1] } }
]
calls.each do |call|
  p call.call
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
end

# A block forwarded with `...` reaches to_h too, directly or through another
# forwarding method, and so does a send of :to_h with `...`.
F = Struct.new(:x) do
  def to_h
    super
  end
end

def fwd_to_h(obj, ...) = obj.to_h(...)
def fwd_twice(...) = fwd_to_h(...)
def fwd_send(obj, ...) = obj.send(:to_h, ...)

forwarded = [
  -> { fwd_to_h(F.new(1)) { |k, v| [k, v + 1] } },
  -> { fwd_twice(F.new(1)) { |k, v| [k, v + 1] } },
  -> { fwd_send(F.new(1)) { |k, v| [k, v + 1] } }
]
forwarded.each do |call|
  p call.call
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
end

# A super with a block hands it to the parent's method of that name, which
# forwards it on to to_h with `...`.
H = Struct.new(:x) do
  def to_h
    super
  end
end

class Converter
  def convert(obj, ...)
    obj.to_h(...)
  end
end

class BlockConverter < Converter
  def convert(obj)
    super(obj) { |k, v| [k, v + 1] }
  end
end

begin
  p BlockConverter.new.convert(H.new(1))
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
end
