class Numeric; def ny = yield(self); end
p 3.ny { |n| nil }
p 1.5.ny { |n| n > 1 ? nil : 2 }
