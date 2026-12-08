# `o.method(:c)` with `o` a boxed object of a class that has no `c`,
# where a module of the program defines one: CRuby's NameError at the
# capture, and a Method for the classes that have it.
module X
  def c = 1
end
class M; end
class N
  include X
end
class Q
  def c = 2
end
o = [M, nil][0].new
begin
  o.method(:c)
  puts "no error"
rescue NameError => e
  puts e.message
end
[N, Q, M].each do |k|
  v = [k, nil][0].new
  begin
    p v.method(:c).call
  rescue NameError => e
    puts e.message
  end
end
