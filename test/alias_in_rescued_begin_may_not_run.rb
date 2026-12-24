# An alias in a rescued begin, after a statement that may raise or in a
# rescue clause, is made where the run reaches it and not otherwise.
class Several
  def m = 1
  def n = 2
  begin
    Integer(ARGV[0] || "1")
    alias b m
    alias_method :c, :n
  rescue ArgumentError
    alias d n
  end
  begin
    Integer(ARGV[0] || "x")
    alias e m
  rescue ArgumentError
    alias f n
  end
  def m = 10
end
s = Several.new
p s.b, s.c, s.f, s.m
%i[d e].each do |nm|
  begin
    s.__send__(nm)
  rescue NoMethodError => x
    p x.name
  end
end
p "a".__send__([:b, :itself][ARGV.size])
class Branchy
  def n = 2
  if ARGV.size < 9
    alias_method :c, :n
  else
    alias_method :d, :n
  end
end
p Branchy.new.c
begin
  Branchy.new.d
rescue NoMethodError => x
  p x.name
end
