# A visibility word around the last def leaves the name as the block's value.
class Kept
  def shown = hidden
end

def define_hidden
  Kept.module_eval do
    private def hidden = "hidden"
  end
end

p Kept.private_method_defined?(:hidden)
p define_hidden
p Kept.new.shown, Kept.private_method_defined?(:hidden)
def protect_it = Kept.class_eval { protected def inside = 2 }
p protect_it
p Kept.protected_method_defined?(:inside)
def publish_it = Kept.module_eval { public def outside = 3 }
p publish_it
p Kept.new.outside
