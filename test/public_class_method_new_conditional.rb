# A private `new` the program gives Class, made public again for a class by a
# `public_class_method :new` that may not run or that runs after the call's
# method is defined: Class#new where the word has run, the private method
# (or the class's method_missing) where it has not.
class Class
  private
  def new(*args) = [:own, name, *args]
end

class Hash
  def self.method_missing(name, *args) = [:missing, name, args]
end
p Hash.new(1)
if ARGV.empty?
  class Hash
    public_class_method :new
  end
end
p Hash.new, Hash.new(2, 3)

class Taken; end
class Skipped; end
class Skipped2
  def self.method_missing(name, *args) = [:missing, name]
end
if ARGV.empty?
  class Taken
    public_class_method :new
  end
else
  class Skipped
    public_class_method :new
  end
  class Skipped2
    public_class_method :new
  end
end
p Taken.new(Taken.new(4))
begin
  p Skipped.new
rescue NoMethodError => e
  puts e.message
end
p Skipped2.new
p Skipped.send(:new, 5)

class Object; end
def make(a) = Object.new(a)
begin
  make(1)
rescue NoMethodError => e
  puts e.message
end
class Object
  public_class_method :new
end
p make(6)

# (nested calls)
p Taken.new(Taken.new(Taken.new(Taken.new(Taken.new(Taken.new(Taken.new(Taken.new(8))))))))
