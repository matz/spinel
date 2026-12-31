class Red
  def method_missing(name, *args, &block) = [:red, name, args, block&.call(1)]
  def respond_to_missing?(name, priv = false) = true
end

class String
  def method_missing(name, *args) = name == :tone ? [:string, self, args] : super
end

def ask(obj, name) = obj.__send__(name)
def visit(obj)
  [:tone].each { |name| p ask(obj, name) }
end

[Red.new, "text"].each { |obj| visit(obj) }
