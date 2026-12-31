# An exception nothing takes is reported with the text it was raised with,
# also when an ensure it passed through ran a begin of its own: that begin
# opens the handler slot the text had been held in, and a collection inside it
# freed the text. The report then read "ArgumentError (ArgumentError)", or
# whatever had been put in its place.
def cleanup
  rows = []
  begin
    raise "no rows" if rows.size > 1
    GC.start
    2000.times { |i| rows << "row #{i} #{i * 7}"; rows.clear if i % 500 == 0 }
    GC.start
  rescue IOError
    puts "not reached"
  end
  puts "cleaned up"
end

def work(number)
  yield number
ensure
  cleanup
end

begin
  work(1) { |n| raise ArgumentError, "text number #{n}" }
rescue => e
  p e.message
end

Mutex.new.synchronize do
  work(2) { |n| raise ArgumentError.new("text number #{n}") }
end
