class Object
  def eval(s) = [:obj, s]
end
src = ARGV.empty? ? "1" : "2"
p "s".eval(src)
p "s".send(:eval, src)
p [1].send(:eval, src)
p self.eval(src)
