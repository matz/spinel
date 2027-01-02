# An empty Array argument has no element type when the other calls of the
# method have typed its parameter: a class test on the parameter still sees
# the Array
def cls(o)
  if o.is_a?(Array) then "array #{o.size}" else "other #{o.class}" end
end
def outer(o) = cls(o)
def kind(o:)
  o.is_a?(Array) ? "array" : "no array"
end
def both(o) = o.is_a?(Array) && o.empty?
def none(o)
  return "nothing" unless o.is_a?(Array)
  "array"
end
def hsh(o)
  if o.is_a?(Hash) then "hash" else "other #{o.class}" end
end
def pick(o)
  case o
  when Hash then "hash"
  when Array then "array"
  else "other"
  end
end
class Box
  def initialize(v)
    @t = v.is_a?(Array) ? "array" : "single"
  end
  attr_reader :t
end
class Sub < Box
  def initialize(v)
    super(v)
  end
end
def walk(o)
  if o.is_a?(Hash)
    o.each { |k, v| walk(k.to_s); walk(v) }
  elsif o.is_a?(Array)
    o.empty? ? puts("empty") : o.each { |x| walk(x) }
  else
    puts "scalar #{o}"
  end
end
e = []
puts outer([]), cls(3)
puts kind(o: e), kind(o: 5)
p both(e), both(1.5)
puts none(e), none(:a)
h = {}
puts hsh(h), hsh([1])
puts pick(h), pick([1])
f = Array.new
puts Sub.new(f).t, Box.new("s").t
walk([])
# ...through another name of the method, or a Method object of it
def named(o)
  if o.is_a?(Array) then "array #{o.size}" else "other #{o.class}" end
end
alias second named
alias third second
puts third(e), send(:second, e), named(3)
def held(o) = o.is_a?(Array) ? "array" : "other"
alias held_too held
m = method(:held)
puts m.call(e), m[e], m.(e), method(:held_too).call(e), m.to_proc.call(e), held(3)
def give(o) = yield(o)
def given(o) = o.is_a?(Array) ? "array" : "other"
puts give(e, &method(:given)), given(3)
class Test
  def pick(o)
    case o
    when Array then "array"
    else "other"
    end
  end
  alias_method :other, :pick
  def self.kind(o) = o.is_a?(Hash) ? "hash" : "other"
  class << self
    alias sort_of kind
  end
  def bound(o) = o.is_a?(Array) ? "array" : "other"
end
puts Test.new.other(e), Test.new.public_send(:other, e), Test.new.pick(3)
puts Test.sort_of(h), Test.kind(3)
puts Test.instance_method(:bound).bind_call(Test.new, e), Test.new.bound(3)
