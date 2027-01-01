# `self.class.class_eval { def m; end }` in a method defines m when the method
# runs, and not before.
class Text
  def add = self.class.class_eval { def to_s = "late" }
end
t = Text.new
p t.to_s == "late"
t.add
p t.to_s, "#{t}", Text.new.to_s

class Never
  def later = self.class.class_eval { def made = :late }
end
p Never.new.respond_to?(:made)
begin
  Never.new.made
rescue NoMethodError => e
  puts e.message
end

class Two
  def later(_n)
    self.class.class_exec do
      def made = :late
      def more(x) = x + 1
    end
  end
  def first = :first
end
two = Two.new
p two.respond_to?(:more)
two.later(1)
p two.made, two.more(2), two.first, Two.new.made

module Outer; end
class Outer::Inner
  def initialize = self.class.class_eval { def made = :inner }
end
p Outer::Inner.new.made

class Top
  def later = self.class.class_eval { def made = :late }
end
class Below < Top; end
p Top.new.respond_to?(:made), Below.new.respond_to?(:made)

module Mixed
  def later = self.class.class_eval { def made = :late }
end
class Host; include Mixed; end
p Host.new.respond_to?(:made)

# the class below another name of Top2, and a class of the same name in it:
# the def is not made on the wrong class
def try
  yield
rescue NotImplementedError
  nil
end
class Top2
  def later = self.class.class_eval { def made = :late }
end
Again = Top2
class Below2 < Again; end
try { Below2.new.later }
p Top2.new.respond_to?(:made)

class Same
  class Same; end
  def later = self.class.class_eval { def made = :late }
end
try { Same.new.later }
p Same::Same.new.respond_to?(:made)
