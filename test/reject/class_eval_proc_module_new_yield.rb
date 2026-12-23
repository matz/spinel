# a `new` with no block parameter runs the block of Module.new by `yield`
class Target; end
def Module.new
  yield
end

b = proc do
  Module.new do
    def hi = "hi"
  end
end
Target.class_eval(&b)
puts Target.new.hi
