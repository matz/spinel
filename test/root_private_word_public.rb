# A class that opens a name again with `public :name` answers its own instances, the others stay closed
class Object
  private :methods, :frozen?
end

class Opens
  public :methods
end

class Sub < Opens; end

def attempt
  yield
rescue NoMethodError => e
  e.message
end

p Opens.new.methods.class
p Sub.new.methods.class
puts attempt { Opens.new.frozen? }
puts attempt { 1.methods }
puts attempt { "s".methods }
puts attempt { Sub.new.frozen? }
