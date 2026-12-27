# A def under a condition that does not run, in a private section after a
# public def of the name, leaves the public def as it is; where it runs,
# the method is private.
class CdsV
  def accept(n) = n
  private
  def accept(a0) = 1 unless ARGV.size < 100
end
p CdsV.new.accept(5)

class CdsW
  def take(n) = n * 2
  private
  if ARGV.size > 100
    def take(a0) = 1
  end
end
p CdsW.new.take(4)

class CdsP
  private
  def hid = 1
  public
  def hid = 2 if ARGV.size > 100
end
begin
  CdsP.new.hid
rescue NoMethodError => e
  p e.name
end

class CdsVisitor
  DISPATCH = { cat: :visit_cat, lit: :visit_lit }
  def accept(node) = visit(node)
  private
  def visit(node) = send(DISPATCH[node.first], node)
  def visit_cat(node) = "cat(#{node.last.map { accept(_1) }.join(", ")})"
  def accept(a0) = 1 unless ARGV.size < 100
  def visit_lit(node) = "lit #{node.last}"
end
p CdsVisitor.new.accept([:cat, [[:lit, 1], [:lit, 2]]])
