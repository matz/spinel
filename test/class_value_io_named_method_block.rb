# A class method with the name of an IO's, called with a block on a value
# that may be the class or nil, runs the class's method.
class Source
  def self.read = yield
  def self.write(a) = yield(a)
  def self.gets = yield + "!"
  def self.close = yield
end

k = ARGV.empty? ? Source : nil
p k.read { 1 }
p k.write(3) { |x| x + 1 }
p k.gets { "line" }
p k.close { :closed }

n = ARGV.empty? ? nil : Source
begin
  n.read { 1 }
rescue NoMethodError => e
  puts e.message
end
