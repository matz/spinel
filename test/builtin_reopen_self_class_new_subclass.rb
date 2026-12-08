# self.class.new in a method added to Hash or Array, called on an
# instance of a subclass, builds an instance of the subclass.

class Hash
  def mk = self.class.new
  def mk0 = self.class.new(0)
  def deep_keys(&block)
    result = self.class.new
    each { |k, v| result[yield(k)] = v.is_a?(Hash) ? v.deep_keys(&block) : v }
    result
  end
end

class Sub < Hash
  def sub? = true
end

r = {a: 1}.mk
r[:z] = 2
p r, r.class
p({1 => "s"}.mk0[:nope])

s = Sub.new
s[:k] = 1
r2 = s.mk
r2[:q] = 3
p r2, r2.class, r2.sub?
p s.mk0[:nope], s.mk0.class

n = Sub.new
n["a"] = Sub.new
n["a"]["b"] = 1
t = n.deep_keys { |k| k.to_sym }
p t, t.class, t[:a].class
p({"a" => {"b" => 1}}.deep_keys(&:to_sym))

class Array
  def mk = self.class.new
  def mk3 = self.class.new(3, :x)
end

class ASub < Array; end

p ASub.new.mk.class, ASub.new.mk3, ASub.new.mk3.class
p [1].mk.class, [1].mk3
