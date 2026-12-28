# A class whose method calls a name Object answers, where a class
# below it has its own method of the name: the object's class picks, as
# between any two classes of the program.
class Plain
  def ask = [frozen?, respond_to?(:nothing), itself.equal?(self)]
  def ask_self = self.frozen?
  def ask_tap = tap { |x| p x.class }.class
  def ask_then = self.then { |x| x.class }
  def ask_hash = hash == hash
  def ask_dup = dup.class
  def ask_is = [is_a?(Comparable), instance_of?(Plain), nil?]
  def put(v)
    instance_variable_set(:@v, v)
    instance_variable_get(:@v)
  end
  def count_in
    n = 0
    tap { |x| n += 1 }
    n
  end
  def stopped = tap { |x| break :out }
end
class Odd < Plain
  def frozen? = :odd
  def respond_to?(*) = :any
  def tap = 3
  def hash = rand
  def dup = "copy"
  def is_a?(k) = [:is, k]
  def nil? = 0
  def instance_variable_get(n) = [n, super]
end
class Twice < Plain
  def tap
    yield 1
    yield 2
    :twice
  end
  def then = yield(self) == Twice ? :own : :other
end
class Same < Plain
end
[Plain.new, Odd.new, Twice.new, Same.new].each do |o|
  p o.ask, o.ask_self, o.ask_tap, o.ask_then, o.ask_hash, o.ask_dup, o.ask_is
  p o.put(4), o.count_in, o.stopped
end

# names whose overrides the calls do not reach yet: an object of the class
# itself keeps Object's own
class Wide
  def ask = [methods.include?(:ask), method(:two).call, singleton_methods, to_enum(:two).class]
  def two = 2
  def left = self.then { |x| break :left }
  def back
    yield_self { |x| return :back }
  end
  def evaluated = instance_eval { break two }
end
class Narrow < Wide
  def methods = []
  def method(name) = name
  def singleton_methods = 1
  def to_enum(*) = 2
  def then = 3
  def yield_self = 4
  def instance_eval = 5
end
Narrow.new
w = Wide.new
p w.ask, w.left, w.back, w.evaluated

# a private override, one a module brings, and one made after a first call
module Shown
  def inspect = "shown"
end
class Base
  def ask = inspect.sub(/0x\h+/, "")
  def ask_text = self.to_s.sub(/0x\h+/, "")
end
class Hidden < Base
  private def to_s = "hidden"
end
class Mixed < Base
  include Shown
end
class Late < Base
end
p Base.new.ask, Base.new.ask_text, Hidden.new.ask_text, Mixed.new.ask
p Late.new.ask_text
class Late
  def to_s = "late"
end
p Late.new.ask_text, Base.new.ask_text
