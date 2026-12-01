# A lazy map, select or filter_map over a program Enumerable whose each
# yields several values binds them as the eager form does.
class Rows
  include Enumerable
  def each
    yield(*[1, 2])
  end
end
p Rows.new.lazy.map { |*args| args }.to_a
p Rows.new.lazy.map { |a| a }.to_a
p Rows.new.lazy.map { |a, b| [a, b] }.to_a
p Rows.new.lazy.select { |*a| true }.to_a
