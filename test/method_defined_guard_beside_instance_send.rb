# A send of a name the run time gives, on self in an instance method of a
# plain class (Journey's visitors dispatch so), that runs ahead of a class
# body's method_defined? guard: the object answers none of Module's methods
# that change a class's methods, so the guard is answered as written
class Visitor
  DISPATCH = { cat: :visit_cat, lit: :visit_lit }

  def accept(node) = visit(node)

  private

  def visit(node) = send(DISPATCH[node.first], node)
  def visit_cat(node) = "cat(#{node.last.map { accept(_1) }.join(", ")})"
  def visit_lit(node) = "lit #{node.last}"
end

p Visitor.new.accept([:cat, [[:lit, 1], [:lit, 2]]])

class Table < Hash
  alias_method :regular_writer, :[]= unless method_defined?(:regular_writer)

  def store_name(k, v) = regular_writer(k.to_s, v)
end

t = Table.new
t.store_name(:a, 1)
p t
