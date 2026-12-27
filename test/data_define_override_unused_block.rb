A = Data.define(:x) { def twice = x * 2 }
p A.new(2).twice
def Data.define(*names)
end
R = Data.define(:a) { |*| break 9 }
p R
p(Data.define(:a) { break 9 })
b = Data.define(:a, :b) { 1 }
p b
