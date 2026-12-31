[0, 1, 2, 3, -1, 4].each do |k|
  a = [1, 2, 3]
  rows = []
  result = a.combination(k) do |row|
    rows << row
    row << :end
    a.clear
  end
  p result.equal?(a), rows
end

a = [1, 2]
a.combination(1) do |row|
  a << 3 if a.length == 2
  p row
end

count = Object.new
def count.to_int = 2
p [1, 2, 3].combination(count) { |x, y| break [x, y] }
p [1, 2, 3].combination(2.5) { |row| p row }
begin
  [1].combination("1") { }
rescue TypeError => e
  p e.message
end
