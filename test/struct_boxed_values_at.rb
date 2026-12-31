# Boxed Struct#values_at follows Struct's bounds rules (IndexError on out-of-
# range integer offsets, RangeError on ranges starting before the front, nil
# past the end of a range), matching typed Struct#values_at.
Pair = Struct.new(:a, :b)

def box_receiver(flag)
  flag ? Pair.new(10, 20) : [10, 20]
end

r = box_receiver(true)
p r.values_at
p r.values_at(0, -1, 1, -2)
p r.values_at(0..2)
p r.values_at(0...2)

[2, -3].each do |i|
  begin
    p r.values_at(i)
  rescue IndexError => e
    p [i, e.class, e.message]
  end
end

begin
  p r.values_at(-3..0)
rescue RangeError => e
  p [:rng, e.class]
end

# Array on the same boxed path still answers nil for out-of-range offsets.
p box_receiver(false).values_at(2, -3)
