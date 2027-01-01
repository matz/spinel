# an instance_eval behind a condition that does not run leaves the builtin's
class Integer
  def instance_eval; yield :own; end if ARGV.size > 0
end
class String
  def instance_exec(a); yield a; end if ENV["SPINEL_NO_SUCH_NAME"]
end
module Own
  def instance_eval; yield :own; end
end
class Float
  include Own if ARGV.size > 0
end
p 3.instance_eval { self + 1 }
p "s".instance_exec(2) { |a| self * a }
p 1.5.instance_eval { self * 2 }

# a def in a method that runs after the call
def install
  Hash.class_eval do
    def instance_eval; yield :own; end
  end
end
p({ a: 1 }.instance_eval { size })
install
