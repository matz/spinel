if ARGV.size > 5
  class Class
    def zork = "zork #{name}"
  end
end
begin
  p String.zork
rescue NoMethodError
  puts "NoMethodError"
end
if ENV["NOPE_X"].nil?
  class Class; def zork2 = 2; end
else
  class Class; def zork2 = 1; end
end
p String.zork2
