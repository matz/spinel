# A subclass of a reopened RuntimeError overrides a method the reopening adds,
# under a name a builtin exception reader also has (tag): a bare rescue reaches the override
class RuntimeError
  def tag = "RT"
end
class MyErr < RuntimeError
  def tag = "MY"
end
class Other < RuntimeError
end
[MyErr, Other, RuntimeError].each do |k|
  begin
    raise k, "m"
  rescue => e
    puts e.tag
  end
end
begin
  throw :zz
rescue => e
  p e.tag
end
begin
  raise ArgumentError, "a"
rescue => e
  begin
    e.tag
  rescue NoMethodError => n
    puts n.message
  end
end
