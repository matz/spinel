def g(str, n)
  out = []
  a = str.split(";")
  i = 0
  begin
    a.each { |x| x << "!"; out << x }
    i += 1
    raise "again" if i < 2
  rescue
    retry
  end
  out
end
p g("a;b", 2)
