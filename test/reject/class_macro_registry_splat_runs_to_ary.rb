# concat asks each argument for to_ary, the program's own of true. It writes the
# state the macro reads next: CRuby defines a_false.
class TrueClass
  def to_ary
    Form.instance_variable_set(:@enabled, false)
    [1]
  end
end
class Form
  @list = []
  def self.make(name)
    @enabled = true
    args = [true]
    @list.concat(*args)
    define_method("#{name}_#{@enabled}") { 1 }
  end
  make :a
end
p Form.instance_methods(false)
