t1 = Time.at(0).utc
t2 = Time.at(3).utc
e = (t1..t2).step(1)
p e.class
p e.size
p (t1..).step(60).first(2).map(&:to_i)
