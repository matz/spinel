# A blockless Array#rfind and String#scrub! with a block on a value that
# may hold more than one type answer as they do on a receiver known to be
# an Array or a String; another class still raises NoMethodError.
a = [[3, 1, 2], :k][0]
e = a.rfind
p e.class
p e.each { |x| x > 1 }
p a.rfind.to_a
p a.rfind { |x| x < 3 }

def rf(t, &b) = t.rfind(&b)
rf("x") if ARGV.size > 99
p rf([3, 1, 2]).class
p rf([3, 1, 2]) { |x| x > 2 }

w = [[3, 1, 2], "k"][1]
begin
  w.rfind
rescue NoMethodError => ex
  p ex.message
end

s = ["ok".dup, :k][0]
p(s.scrub! { |x| "?" })
t = ["a\xffb".dup, :k][0]
p(t.scrub! { |x| "<#{x.unpack1("H*")}>" })
p t
u = ["c\xffd".dup, 1][0]
begin
  u.scrub!("*") { |x| "?" }
rescue ArgumentError => ex
  p ex.message
end
p u.scrub!("*")
k = ["ok".dup, :k][1]
begin
  k.scrub! { |x| "?" }
rescue NoMethodError => ex
  p ex.message
end
