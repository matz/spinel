# `[]` of a Struct class kept under another name and then redefined, in a block that may run no time or a branch
a = [:once]
a = nil if ARGV.size > 99

a.each do
  Row = Struct.new(:x)
  class << Row
    alias saved []
    def [](n) = saved(n + 1)
  end
end

def make(k) = k[7]

p Row[1], Row.saved(1), Row.new(1)
p Row.public_send(:[], 6), Row.send(:saved, 5), Row.respond_to?(:saved)
p make(Row), [1, 2].map { |v| Row[v] }

if ARGV.empty?
  Pair = Struct.new(:l, :r)
  class << Pair
    alias kept []
    def [](l, r) = kept(r, l)
  end
end
p Pair[1, 2], Pair.kept(1, 2)

# the class is not made where the block does not run
none = ARGV.empty? ? [] : [1]
none.each do
  Gone = Struct.new(:x)
  class << Gone
    alias saved []
    def [](n) = saved(n + 1)
  end
end
begin
  p Gone[1]
rescue NameError => e
  puts e.message
end

# only the alias is in the block
Plain = Struct.new(:x)
none.each do
  class << Plain
    alias saved []
  end
end
p Plain[1], Plain.respond_to?(:saved)
begin
  p Plain.saved(1)
rescue NoMethodError => e
  puts e.message
end

Other = Struct.new(:x)
if none[0]
  class << Other
    alias saved []
  end
end
p Other[1], Other.respond_to?(:saved)
begin
  p Other.saved(1)
rescue NoMethodError => e
  puts e.message
end
