# A program's own class method of the name, and one it undefines, for a runtime string.
class Own
  def self.class_eval(x) = [:class_eval, x]
  def self.module_eval(x) = [:module_eval, x]
  def self.eval(x) = [:eval, x]
end
class Gone
  undef eval
  def go(s) = self.eval(s)
  class << self
    undef class_eval
  end
end
src = ARGV.empty? ? "1" : "2"
p Own.class_eval(src), Own.module_eval(src), Own.send(:eval, src)
begin
  Gone.new.go(src)
rescue NoMethodError
  puts "NoMethodError"
end
begin
  Gone.class_eval(src)
rescue NoMethodError
  puts "NoMethodError"
end
