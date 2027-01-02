# instance_methods and its kin with a splat: no argument, one, or too many, as the run has it
class P
  def pu = 1
  private def pr = 1
end
class D < P
  def du = 1
  private def dr = 1
  protected def dp = 1
end
def pick(l) = l.select { |m| %i[pu pr du dr dp].include?(m) }.sort
def lists(*a)
  p pick(D.instance_methods(*a)), pick(D.public_instance_methods(*a))
  p pick(D.private_instance_methods(*a)), pick(D.protected_instance_methods(*a))
end
lists
lists(true)
lists(false)
lists(nil)
$none = []
@list = [false]
p pick(D.private_instance_methods(*$none)), pick(D.private_instance_methods(*@list))
p pick(D.instance_methods(*false)), pick(D.instance_methods(*nil))
p [[], [false]].map { |l| pick(D.private_instance_methods(*l)) }
def count = (puts "once"; [false])
p pick(D.private_instance_methods(*count))
begin
  lists(1, 2)
rescue ArgumentError => e
  puts e.message
end

# a class named by its path, with a splat or a flag only the run knows
module Outer
  class Inner < D
    private def ir = 1
  end
end
def inner(*a) = Outer::Inner.private_instance_methods(*a).include?(:pr)
p inner, inner(false), ::Outer::Inner.private_instance_methods(*[false])
flag = [false, true][0]
p Outer::Inner.private_instance_methods(flag)

# a class held in a variable
held = D
@held = D
none = [false]
p held.private_instance_methods(*none), @held.private_instance_methods(*none), held.instance_methods(*[false]).sort
