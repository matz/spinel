module Feature
  def work = 1
  def self.hide
    private :work
  end
end
class Parent
  def work = 2
end
class Child < Parent
  prepend Feature
  private :work unless ARGV.empty?
end
def query(n)
  p Child.public_method_defined?(n, true)
  p Child.private_method_defined?(n, true)
  p Child.private_method_defined?(n, false)
end
query(:work)
Feature.hide
query(:work)
