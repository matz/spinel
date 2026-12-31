# The stores are the program's own methods, or run one of its own, which
# write the state the macro reads next: CRuby defines a_false, b_false,
# c_false and d_false.
class Sink
  def add(names) = Form.instance_variable_set(:@enabled, false)
  alias update add
end
class TrueClass
  def to_ary
    Form.instance_variable_set(:@enabled, false)
    [1]
  end
end
class Array
  def to_str
    Form.instance_variable_set(:@enabled, false)
    "x"
  end
end
class Names
  def to_ary
    Form.instance_variable_set(:@enabled, false)
    [:x]
  end
end
class Form
  @sink = Sink.new
  @text = +""
  @list = []
  def self.aliased(name)
    @enabled = true
    names = [:x]
    @sink.update(names)
    define_method("#{name}_#{@enabled}") { 1 }
  end
  def self.text(name)
    @enabled = true
    names = [:x]
    @text << names
    define_method("#{name}_#{@enabled}") { 1 }
  end
  def self.splat(name)
    @enabled = true
    args = [true]
    @list.concat(*args)
    define_method("#{name}_#{@enabled}") { 1 }
  end
  def self.object(*args)
    @enabled = true
    @list.concat(*args)
    define_method("d_#{@enabled}") { 1 }
  end
  aliased :a
  text :b
  splat :c
  object Names.new
end
p Form.instance_methods(false)
