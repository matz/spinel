class Base
  def self.define(name: nil, &block)
    Class.new(self) do
      define_method(:name) { name } if name
      class_eval(&block) if block
    end
  end
end
class Tool < Base; end
class Res < Base; end
a = Tool.define(name: "x"); b = Res.define(name: "y"); c = Tool.define(name: "z")
p a.new.name, b.new.name, c.new.name, a.superclass, b.superclass, a == c, a.new.is_a?(Tool)
d = Tool.define
p d.new.respond_to?(:name), d.superclass
e = Tool.define(name: "e") { @tag = 7 }
p e.new.name, e.instance_variable_get(:@tag)
f = Base.define(name: "f")
p f.new.name, f.superclass
