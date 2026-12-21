# A literal class-body edit takes effect only at the statement that runs.
class Parent
  def hidden = :parent
  def restored = :parent
  def retained = :parent
end

class Child < Parent
  def restored = :child
  def retained = :child
end

child = Child.new
klass = ARGV.empty? ? Child : Parent
capture = -> { klass.instance_method(:restored) }
old = capture.call
p child.hidden
p child.restored
p Child.method_defined?(:hidden)
p Child.instance_methods(false).include?(:restored)

class Child
  if ARGV.empty?
    undef_method :hidden
  end
  unless ARGV.empty?
    remove_method :retained
  end
  1.times { remove_method "restored" }
end

p Child.method_defined?(:hidden)
p child.respond_to?(:hidden)
begin
  child.hidden
rescue NoMethodError => e
  p e.name
end
p Child.instance_methods(false).include?(:restored)
p child.restored
p child.retained
p old.owner, capture.call.owner
