# a class of the program's: a conditional def that runs takes the call, typed
# and boxed, and its block keeps the caller's self
class K
  def initialize = @v = 7
  def instance_eval(*a); yield :own; end if ARGV.empty?
end
p K.new.instance_eval { @v }
p K.new.instance_eval { self.class }
p K.new.instance_eval { |x| x.inspect }
[K.new, 1][ARGV.size].tap { |o| p o.instance_eval { |x| x.inspect } }
[K.new, 1][ARGV.size + 1].tap { |o| p o.instance_eval { |x| x.inspect } }
