# A dispatcher sends a name the run gives to an object: `target.send(m)`.
# Its body runs before the class includes the module whose hook extends it
# with the method doing the const_get, and a send of a run-time name may
# be a call of that method. Only where the receiver may be a class, as the
# send's own lowering reaches a class method (a constant, self in a class
# method's body, a receiver typed Class): an instance's, as here, reaches
# none, and the bound the include is ordered against stands. Counted, the
# dispatcher's early run erased the bound and the const_get fell back to
# the superclass walk, raising for the module's constant.
module V
  class PresenceValidator; end
  module CM
    def find(k)
      begin
        v = const_get("#{k.to_s.capitalize}Validator")
      rescue NameError
        raise ArgumentError, "Unknown validator: '#{k}'"
      end
      p v
    end
  end
  def self.included(base) = base.extend(CM)
end
class Runner
  def run(target, m, *args) = target.send(m, *args)
end
class Thing
  def hello(x) = puts("hello #{x}")
end
Runner.new.run(Thing.new, :hello, 1)
class Person
  include V
  find(:presence)
end
Person.find(:presence)
Runner.new.run(Thing.new, [:hello].first, 2)
begin
  Person.find(:nope)
rescue ArgumentError => e
  puts e.message
end
