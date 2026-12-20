class RuntimeError
  def tag = "RT"
end
class MyErr < RuntimeError
  def tag = "MY" if ARGV.size < 100
end
class SupErr < RuntimeError
  def tag = super + "!"
end
class Plain < StandardError
  def tag = "P" if ARGV.size < 100
end
[MyErr, SupErr, Plain].each do |k|
  begin
    raise k, "m"
  rescue => e
    puts e.tag
  end
end
begin
  throw :nope
rescue => e
  p e.class, e.tag
end
begin
  raise "plain"
rescue => e
  puts e.tag
end
