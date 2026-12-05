# instance_method on self, in a module's class method or its body, takes
# the module's own method, though no class includes the module. Each form
# has its own module, so no other capture retains its methods.
module Bare
  if RUBY_VERSION > "1"
    def self.apply = instance_method(:inspect)
  end

  def inspect = "#<Bare>"
end

module Named
  def self.named = self.instance_method(:label)

  def label = "named label"
end

module Body
  def label = "body label"

  LABEL = instance_method(:label)
end

p Bare.apply.name
p Bare.apply.owner
p Named.named.name
p Named.named.owner
p Body::LABEL.name
p Body::LABEL.owner
