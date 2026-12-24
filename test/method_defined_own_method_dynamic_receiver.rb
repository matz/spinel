class Opt
  def method_defined?(n) = "opt:#{n}"
  def x; end
end
def chk(c) = c.method_defined?(:x)
p chk(Opt.new)
p chk(Opt)
