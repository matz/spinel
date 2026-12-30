# `self.send(:puts, a)` beside classes with a puts of their own, a method_missing, which does not hide Kernel's, and an
# undef
class Own
  def go = self.send(:puts, "z")
  def puts(x) = p([:own, x])
end
Own.new.go
class Missing
  def method_missing(n, *a) = p([n, a])
  def respond_to_missing?(*) = true
  def go = self.send(:puts, "kernel")
end
Missing.new.go
class Undef
  undef_method :puts
  def go = self.send(:puts, "z")
end
begin
  Undef.new.go
rescue NoMethodError
  puts "undefined"
end
