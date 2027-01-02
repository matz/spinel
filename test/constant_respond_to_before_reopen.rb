# respond_to? and defined? by a literal name, asked of an object a constant holds, answer for the class as it is where
# they run: a body that reopens the class below is not read yet.
class Plain; end
class Base; end
class Below < Base; end
module Mixed; end
class Includer; include Mixed; end
class Asker
  def ask = respond_to?(:zip2)
  def asked = defined?(self.zip2)
end
PLAIN = Plain.new
BELOW = Below.new
MIXED = Includer.new
ASKER = Asker.new

def answers
  p PLAIN.respond_to?(:zip2), PLAIN.respond_to?("zip2"), PLAIN&.respond_to?(:zip2), defined?(PLAIN.zip2)
  p PLAIN.respond_to?(:hidden), PLAIN.respond_to?(:hidden, true), PLAIN.respond_to?(:size2=)
  p BELOW.respond_to?(:zip2), MIXED.respond_to?(:zip2), ASKER.ask, ASKER.asked
  p PLAIN.respond_to?(:zip2) ? PLAIN.zip2 : :none
end
p PLAIN.respond_to?(:zip2), BELOW.respond_to?(:zip2), MIXED.respond_to?(:zip2)
answers

class Plain
  def zip2 = 1
  attr_writer :size2
  private def hidden = 2
end
class Base; define_method(:zip2) { 3 }; end
module Mixed; def zip2 = 4; end
class Asker; def zip2 = 5; end
p PLAIN.respond_to?(:zip2), BELOW.respond_to?(:zip2), MIXED.respond_to?(:zip2)
answers

class Plain; undef zip2; end
answers

# a class the constant names answers for its own methods, before and after
class Kept; def self.zip3 = 6; end
NAMED = Kept
p NAMED.respond_to?(:zip3), Kept.respond_to?(:zip4), defined?(Kept.zip4)
class Kept; def self.zip4 = 7; end
p Kept.respond_to?(:zip4), defined?(Kept.zip4)
