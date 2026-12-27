begin
  p Marshal.load("\x04\b/\x06(\x00".b)
rescue => e
  p e.class
end
puts "alive"
