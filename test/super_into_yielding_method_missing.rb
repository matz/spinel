# A super into a method whose own super reaches no method: CRuby calls the
# receiver's method_missing there, here one a subclass defines that yields,
# and its value is the String.
class P
  def g = super
end
class C < P
  def g = ["c", super]
end
class D < C
  def method_missing(name, *args) = "mm:#{name}#{yield if block_given?}"
  def respond_to_missing?(name, priv = false) = true
end
p D.new.g
