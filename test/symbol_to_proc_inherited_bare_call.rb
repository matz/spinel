class Base
  def run = hook(:upcase)
end
class Sub < Base
  def hook(f) = f.to_proc.call("ab")
end
p Sub.new.run
p Sub.new.hook(->(x) { x * 2 })
