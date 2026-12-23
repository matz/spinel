# A mixin in a begin with a rescue, of a module that takes a method away after
# it: the class has the module and not the method.
module Taken; def taken = 1; def left = 2; end
module S1; begin; extend Taken; rescue NameError; end; end
class S2; begin; include Taken; rescue NameError; end; end
module Taken; remove_method :taken; end
p S1.respond_to?(:taken), S2.new.respond_to?(:taken), (S1.taken rescue $!.class)
p S1.respond_to?(:left), S2.new.left
