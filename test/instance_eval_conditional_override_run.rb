# an instance_eval behind a condition that runs takes the call
class Array
  def instance_eval; yield :own; end if ARGV.empty?
end
p [1].instance_eval { |*a| a }
