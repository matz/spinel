class Base; end
class Plugin
  def self.prepend(k) = puts("hook prepend")
  def self.hooks; end
  prepend Base
end
puts "ok"
