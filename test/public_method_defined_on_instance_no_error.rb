class Opt
  def x; end
end
def chk(c) = c.public_method_defined?(:x)
p chk(Opt)
begin
  p chk(Opt.new)
rescue NoMethodError => e
  puts "NoMethodError"
end
