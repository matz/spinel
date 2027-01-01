# a class of the program's: one that does not run leaves a boxed Integer to
# the builtin
class L
  def instance_eval(*a); yield :own; end if ARGV.size > 0
end
[L.new, 1][ARGV.size + 1].tap { |o| p o.instance_eval { |x| x.inspect } }
