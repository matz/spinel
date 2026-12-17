require "socket"
begin
  Socket.new(:BAD, (puts :type; :STREAM))
rescue => e
  p e.class
end
begin
  Socket.new(:BAD, :DGRAM, (puts :protocol; 0))
rescue => e
  p e.class
end
s = Socket.new(:INET, :DGRAM, nil)
p s.class
s.close
