# A class body's list of its own methods, `private_instance_methods(false)`,
# beside a method defined under a condition only the run time decides in
# another class (Object here): the list names none of Object's methods
class Object
  if ENV["NEVER_SET_FLAG"]
    def maybe_there = :there
  end
end

class Visitor
  DISPATCH = {}

  def accept(node) = send(DISPATCH[node.first], node)

  private

  def visit_LIT(n) = "lit #{n.last}"
  def visit_CAT(n) = "cat #{n.last}"

  private_instance_methods(false).sort.each do |pim|
    next unless pim =~ /^visit_(.*)$/
    DISPATCH[$1.to_sym] = pim
  end
  p instance_methods(false).sort
end

# (a module's conditional def an include copies in is the module's)
module Maybe
  if ENV["NEVER_SET_FLAG"]
    def maybe = :there
  end
end

class Holder
  include Maybe
  def own = :own
end

v = Visitor.new
p v.accept([:LIT, 1])
p v.accept([:CAT, 2])
p Visitor::DISPATCH
p Holder.instance_methods(false)
p Holder.new.own
