# a class handed to a method that evaluates its block on it, where another call
# gives the parameter no value or one that is no class
class Closed
  class << self
    attr_accessor :shade
  end
  def self.tag = "tag"
end
class Other
  class << self
    attr_accessor :shade
  end
end
twice = proc { |x| on_block() if ARGV.size > 99; x * 2 }
def on_block(k, &b) = k.class_eval(&b)
on_block(Closed) { self.shade = 3; p shade; p self, tag, name }
on_block(Other) { self.shade = 4; p shade, self }
p twice.call(2)

def ex(k, &b) = k.instance_exec(2, &b)
ex(5) { |n| p self + n } if ARGV.size > 99
ex(Closed) { |n| self.shade = n; p shade, self }
begin
  on_block(nil) { self.shade = 1 }
rescue NoMethodError => e
  puts e.message
end
