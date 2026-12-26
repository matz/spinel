# method(:name) in a class method raises NameError naming the singleton
# class where neither the class nor a class under it has the class method,
# though another class of the program defines one of the name.
class Lacks
  def self.show
    method(:only).call
  rescue NameError => e
    [e.class, e.name, e.message]
  end
  def self.two
    method(:only)
  rescue NameError => e
    [e.class, e.name, e.message]
  end
end
class Has
  def self.only = "only"
end
p Lacks.show, Lacks.two
