p [1, 2, 3, 4].each_slice(2).map { |a, b, c| [a, b, c] }
p [1, 2, 3].each_slice(2).map { |a, b, c| [a, b, c] }
p [1, 2, 3, 4].each_slice(2).map { |(a, b, c)| [a, b, c] }
p [1, 2, 3].each_slice(2).map { |(a, b)| [a, b] }
p [1, 2, 3, 4].each_slice(2).map { [_1, _2, _3] }
p ["a", "b", "c", "d"].each_slice(2).map { |a, b, c| [a, b, c] }
p ["a", "b", "c", "d"].each_cons(2).map { |a, b, c| f = -> { c = 1 }; f.call if a == "z"; [a, b, c] }
p [1.5, 2.5, 3.5, 4.5].each_slice(2).map { |a, b, c| [a, b, c] }
p [1.5, 2.5, 3.5, 4.5].each_slice(2).map { |(a, b, c)| [a, b, c] }
p [1, 2, 3, 4].each_cons(2).map { |a, b, c| [a, b, c] }
p [1, 2, 3, 4].each_cons(2).map { |(a, b, c)| [a, b, c] }
p [1, 2, 3, 4].each_cons(2).map { [_1, _2, _3] }
p [1, 2, 3, 4].each_cons(2).with_index(10).map { |(a, b, c), i| [a, b, c, i] }
p [1, 2, 3, 4].each_cons(2).with_index(10).map { |(a, b, c), i| c = "x" if false; [a, b, c, i] }
p [1, 2, 3, 4].each_slice(2).map { |a, b, c| f = -> { c = 10**30 }; f.call if a == 99; [a, b, c] }
p [1, 2, 3].each_slice(2).map { |a, b, c| f = -> { b = 10**30 }; f.call if a == 99; [a, b, c] }
x = 1
p [x, 2, 3].each_slice(2).map { |(a, b)| [a, b] }
p [x, 2, 3, 4].each_slice(2).map { |a, b, c| f = -> { c = 10**30 }; f.call if a == 99; [a, b, c] }
pa = [x, 2, 3]
pa[0] = nil
p pa.each_cons(2).map { |u, v| f = -> { u = 10**30 }; f.call if v == 99; [u, v] }
p [1, 2, 3, 4].each_cons(2).map { |a, b, c| f = -> { c = 10**30 }; f.call if a == 99; [a, b, c] }
p [1, 2, 3, 4].each_cons(2).with_index(10).map { |x, i| [x, i] }
splat_off = ARGV.empty? ? [10] : [10, 20]
p [1, 2, 3, 4].each_cons(2).with_index(*splat_off).map { |x, i| [x, i] }
dyn_n = ARGV.empty? ? 1 : 2
p [1, 2, 3].each_slice(dyn_n).map { |a, b, c| [a, b, c] }
p [1, 2, 3].each_cons(dyn_n).map { |a, b, c| [a, b, c] }

big_x = ARGV.empty? ? 10**30 : 1
p [big_x, 2, 3, 4].each_slice(2).map { |a, b| [a, b] }
p [big_x, 2, 3, 4].each_cons(2).map { |a, b| [a, b] }
p [big_x, 2, 3, 4].each_slice(2).map { [_1, _2] }

log = []
begin
  [1, 2, 3, 4].each_cons(2).with_index((log << :a; 1), (log << :b; 2)).map { |x, i| [x, i] }
  puts "no error"
rescue ArgumentError => e
  p [log, e.class.name]
end

p [1, 2, 3, 4].each_cons(2).with_index(nil).map { |x, i| [x, i] }
off_nil = ARGV.empty? ? nil : 5
p [1, 2, 3, 4].each_cons(2).with_index(off_nil).map { |(a, b), i| [a, b, i] }
