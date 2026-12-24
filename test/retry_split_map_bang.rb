def g(str)
  out = []
  a = str.split(";")
  i = 0
  begin
    a.map! { |x| x << "!"; out << x; x }
    i += 1
    raise "again" if i < 2
  rescue
    retry
  end
  out
end
p g("a;b")
