# A program's own eval or class_eval is what a send reaches on a builtin
# receiver.
def eval(s) = [:top, s]
class Module
  def class_eval(s) = [:mce, s]
end
src = ARGV.empty? ? "1" : "2"
p "s".send(:eval, src)
p [1].__send__(:eval, src)
p nil.send(:eval, src)
p self.send(:eval, src)
p String.class_eval(src)
