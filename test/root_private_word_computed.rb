# A `public` word whose name the run gives opens a name that a `private` word closed on Object
class Object
  private :methods
end
class Integer
  name = "methods"
  send(:public, name)
end
class String
  def self.open(name) = public(name)
end
String.open("methods")
p 1.methods.class, "s".methods.class
