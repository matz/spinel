class R
  def ok(*a) = a
end
def go(r, n, *a) = r.send(n, *a)
%i[exit raise fail abort throw].each do |n|
  begin
    p go(R.new, n)
  rescue SystemExit, RuntimeError, ArgumentError => e
    p [n, e.class, e.message]
  end
end
begin
  go(R.new, ARGV[0] || :raise, ArgumentError, "m")
rescue ArgumentError => e
  p e.message
end
begin
  go(R.new, ARGV[0] || :nothing, 1)
rescue NoMethodError => e
  puts e.message
end
