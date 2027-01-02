# a method of the program's own named as one of Module's lists takes its splat itself
module Lister
  def self.protected_instance_methods(*a) = a
end
def own(*a) = Lister.protected_instance_methods(*a)
p own, own(1, 2), Lister.protected_instance_methods(*[1, 2])

# ...also one defined without a def
class Defined
  define_singleton_method(:private_instance_methods) { |*a| a }
end
class Aliased
  class << self
    def list(*a) = a
    alias public_instance_methods list
  end
end
def aliased(*a) = Aliased.public_instance_methods(*a)
p Defined.private_instance_methods(*[1, 2]), aliased, aliased(1, 2)
