class T
  def self.name(x) = "top:#{x}"
end
module X
  class T; end
end
p T.name(1)
begin
  p X::T.name(1)
rescue ArgumentError => e
  puts "AE"
end
module Y
  class T; end
  begin
    p T.name(1)
  rescue ArgumentError
    puts "AE2"
  end
end
