# A remove_method by a name the run gives takes the class's own method away:
# a call of it reaches the method behind it with the arguments it was given
# (a subclass's super too), and where nothing is behind it the call raises
# NoMethodError (a super's as CRuby words it). A method whose arguments the
# run types loosely hands them on as they are.
class Animal
  def self.forget(name) = remove_method(name)
  def speak(times) = "..." * times
  def name = "animal"
  def show(v) = "animal #{v}"
end
class Dog < Animal
  def speak(times) = "woof" * times
  def name = "dog"
  def show(v) = "dog #{v.inspect}"
  def log(msg)
    puts "dog: #{msg}"
  end
end
class Puppy < Dog
  def speak(times) = "yip " + super(times)
end
def attempt
  p yield
rescue NoMethodError, NameError => e
  puts "#{e.class}: #{e.message}"
end
a = Animal.new
d = Dog.new
pup = Puppy.new
names = [:speak, "name", :show, :log]
attempt { [a.speak(1), d.speak(2), pup.speak(1)] }
Dog.forget(names[0])
attempt { [a.speak(1), d.speak(2), pup.speak(1)] }
Animal.forget(names[0])
attempt { a.speak(1) }
attempt { d.speak(2) }
attempt { pup.speak(1) }
attempt { [d.respond_to?(:speak), pup.respond_to?(:speak), Puppy.method_defined?(:speak), Dog.method_defined?(:speak)] }
attempt { Animal.forget(names[0]) }
attempt { [a.name, d.name, pup.name] }
begin
  Puppy.forget(names[1])
rescue NameError => e
  puts e.message
end
Dog.forget(names[1])
attempt { [a.name, d.name, pup.name] }
attempt { [d, pup].map(&:name) }
attempt { [d, pup].map { |x| x.send(names[1]) } }
attempt { [a.show(1), d.show("x"), a.show(nil)] }
Dog.forget(names[2])
attempt { [d.show(1), pup.show("x")] }
d.log("before")
Dog.forget(names[3])
attempt { d.log("after") }
