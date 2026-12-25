# A module's included hook that defines a method in the class, through a
# send of define_method or a class_eval block with a def, where the include
# stands under a condition: the method is there when the include ran and
# missing when it did not, and the module keeps none of its own.

module Sender
  def self.included(base) = base.send(:define_method, :twice) { 6 }
end

module Evaler
  def self.included(base)
    base.class_eval { def thrice = 9 }
  end
end

class Ran
  include Sender unless ARGV.any?
  include Evaler unless ARGV.any?
end

class Skipped
  include Sender if ARGV.size > 5
  include Evaler if ARGV.size > 5
end

class Wrapped
  begin
    unless ARGV.any? then include Sender end
    X = 1
  end
end

p Ran.new.twice, Ran.new.thrice
p Ran.new.respond_to?(:twice), Ran.new.respond_to?(:thrice)
p Skipped.new.respond_to?(:twice), Skipped.new.respond_to?(:thrice)
p Skipped.method_defined?(:thrice)
p((Skipped.new.thrice rescue :none))
p Wrapped.new.twice, Wrapped::X
p Evaler.method_defined?(:thrice), Evaler.instance_methods
p Sender.instance_methods
