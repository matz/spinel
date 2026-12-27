# A computed send whose splat is too long for the name raises NoMethodError on
# a boxed receiver that has no such method, and the class's own ArgumentError
# on one that has it.
class K; end
def g(x, m, *a) = x.send(m, *a)
names = ["find_index", "cycle", "flatten", "take", "drop", "uniq"]
[K.new, 1, "s", [3, 1], nil, {a: 1}, (1..3)].each do |x|
  names.each do |m|
    begin
      g(x, m, 1, 2, 3)
      puts "#{m} ran"
    rescue NoMethodError => e
      puts "NoMethodError #{e.message}"
    rescue ArgumentError
      puts "ArgumentError #{m}"
    end
  end
end
