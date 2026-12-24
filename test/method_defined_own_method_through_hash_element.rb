class Opt
  def method_defined?(n) = "opt:#{n}"
  def x; end
end
h = {k: Opt}
p h[:k].new.method_defined?(:x)
o = [Opt.new, 1].first
p o.method_defined?(:x)
