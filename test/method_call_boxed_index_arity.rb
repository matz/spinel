# spinel: int64
s = String.new("hello")
m = s.method(:[])
m = 1 << 70 if ARGV.size > 99
s = { a: 1 } if ARGV.size > 99
begin
  m.call(0, 2, 3)
rescue ArgumentError => e
  puts e.message
end
def check_index(receiver)
  method = receiver.method(:[])
  method = :other if ARGV.size > 99
  begin
    p method.call(0, 2, 3)
  rescue ArgumentError => e
    puts e.message
  end
  begin
    p method.call(0, 2)
  rescue ArgumentError => e
    puts e.message
  end
  begin
    p method.call
  rescue ArgumentError => e
    puts e.message
  end
end
check_index("hello")
check_index([1, 2, 3])
check_index({ 0 => 4 })
