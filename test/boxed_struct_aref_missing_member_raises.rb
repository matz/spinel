# Struct#[] on a Struct held in a value that may hold a String: a name no
# member has is NameError, an offset past the members IndexError, as on a
# typed Struct.
S = Struct.new(:a, :b)
x = S.new(1, nil)
x = "s" if ARGV.size > 99
[:a, :b, :zz, 0, 1, -1, -2, 5, -3, 2].each do |k|
  begin
    p x[k]
  rescue NameError, IndexError => e
    p e
  end
end
r = (begin; p x[:zz]; rescue => e; p e.class; end)
r = (begin; p x[5]; rescue => e; p e.class; end)
y = [S.new(3, 4), 1][0]
p y[:b]
p((y[:q] rescue $!))
p((y[2] rescue $!))
D = Data.define(:a)
z = [D.new(1), S.new(5, 6)][1]
p z[:a]
