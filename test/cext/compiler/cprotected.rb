require_relative "cprotected"
class ProtectedCell
  def read(other)
    other.kept
  end
end
cell = ProtectedCell.new
p cell.read(ProtectedCell.new)
p cell.respond_to?(:kept), cell.respond_to?(:kept, true)
begin
  cell.kept
rescue NoMethodError => e
  p e.class
end
