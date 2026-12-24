class R
  def method_missing(n, *a) = n == :x ? 1 : super(n.to_s, 1)
end
begin
  R.new.w
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end
