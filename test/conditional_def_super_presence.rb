# The subclass's super needs a different missing-method error from a call
# on Parent. That must not affect reflection on Parent's own definitions.
class Parent
end

class Child < Parent
  def installed = super
  def skipped = super
end

x = Parent.new
p x.respond_to?(:installed), Parent.method_defined?(:installed)
p Parent.instance_methods(false).sort
p Parent.instance_methods & [:installed, :skipped]

if ARGV.empty?
  class Parent
    def installed = 1
  end
else
  class Parent
    def skipped = 2
  end
end

p x.respond_to?(:installed), Parent.method_defined?(:installed)
p x.respond_to?(:skipped), Parent.method_defined?(:skipped)
p Parent.instance_methods(false).sort
p Parent.instance_methods & [:installed, :skipped]
