# An instance_eval, class_eval or module_eval of a String only the run knows
# raises NotImplementedError where the call runs, after its operands, so a
# program that only holds one builds. Each String here raises it in CRuby too.
def held
  yield
rescue NotImplementedError
  puts "held"
end

def src = (print "src "; "raise NotImplementedError")
def recv = (print "recv "; +"x")

class Foo
  class_eval("def k = 1")
  %w[a b].each do |n|
    class_eval <<~TEXT
      def #{n} = "#{n}!"
    TEXT
  end
end

module Compiler
  extend self

  def compile(string)
    string.instance_eval <<-RUBY_EVAL, __FILE__, __LINE__
      raise NotImplementedError, "#{string}"
    RUBY_EVAL
    string
  end
end

p Foo.new.k, Foo.new.b

held { recv.instance_eval(src) }
held { recv.instance_eval(src, "name", 1) }
held { [1].instance_eval(src) }
held { {a: 1}.instance_eval(src) }
held { 1.instance_eval(src) }
held { nil.instance_eval(src) }
held { Object.new.instance_eval(src) }
held { [1, "a"][ARGV.size].instance_eval(src) }
held { String.class_eval(src) }
held { Comparable.module_eval(src) }
held { Kernel.module_eval(src) }
held { Foo.class_eval(src) }
held { Foo.new.instance_eval(src) }
held { instance_eval(src) }
held { Compiler.compile(+"x") }

# class_eval is Module's, so another receiver has no such method, and `&.`
# skips a nil one.
class Plain; end
[5, nil, "s", Plain.new].each do |v|
  v.class_eval(src)
rescue NoMethodError => e
  puts e.message
end
begin
  5.send(:class_eval, src)
rescue NoMethodError => e
  puts e.message
end
p nil&.class_eval(src)
