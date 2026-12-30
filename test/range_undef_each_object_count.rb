# each_slice and each_cons of a Range whose each is gone, or is the program's, with a count its to_int gives.
class I; def to_int = 2; end
class Range
  undef each
end
def t; p yield; rescue NoMethodError => e; puts "#{e.class}: #{e.message}"; end
r = (1..3)
i = I.new
t { r.each_slice(I.new).to_a }
t { r.each_slice(i).to_a }
t { r.each_cons(I.new).to_a }
t { r.each_cons(i).to_a }
t { r.each_slice(I.new).class }
t { r.each_slice(2).to_a }
t { [1, 2, 3].each_slice(i).to_a }
