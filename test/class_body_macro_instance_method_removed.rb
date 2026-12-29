# A class method that takes a method which a call on the way has removed raises, though it does not read the local.
class Removed
  def self.erase
    remove_method :foo
  end
  def self.build
    define_method(:foo) { 1 }
    puts "defined"
    erase
    unused = instance_method(:foo)
    define_method(:bar) { 2 }
    puts "not reached"
  end
  build
end
puts "nor here"
