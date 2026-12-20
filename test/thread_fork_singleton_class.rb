# An override of fork does not change what Thread.start does.
class << Thread
  def fork = :custom
end

p Thread.fork
p Thread.start(21) { |n| n * 2 }.value

class Thread
  private_class_method :new
end
p Thread.start { :ok }.value
begin
  Thread.new { 1 }
rescue NoMethodError
  puts "private"
end
