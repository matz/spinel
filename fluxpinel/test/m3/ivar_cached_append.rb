class Row
  def fill(x)
    @a = x
    @b = x + 1
    @c = x + 2
    @d = @e = @f = @g = @h = @i = x
    @j = x + 3
  end
end

def show(row)
  p row.instance_variables.map { |n| [n, row.instance_variable_get(n)] }
end

row = Row.new
row.fill(1)
row = Row.new
row.fill(2)
show(row)
row.remove_instance_variable(:@j)
row.fill(3)
show(row)
row.remove_instance_variable(:@b)
row.fill(4)
show(row)
row = Row.new
row.instance_variable_set(:@b, nil)
row.fill(5)
show(row)
begin
  row.freeze.fill(6)
rescue FrozenError => e
  p e.class
end
show(row)
