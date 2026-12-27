# A call of a lambda with a wrong number of arguments leaves its arguments
# in the slots of the call. The main thread keeps a String in slot 18 while
# another thread collects.
def churn
  a = []
  20000.times { |i| a << "x#{i}" * 3 }
  a.size
end

def bad(l, n)
  l.call(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, "b#{n}" * 3000)
rescue ArgumentError => e
  puts e.message
end

l = lambda { |a, b| [a, b] }
bad(l, ARGV.size)
3.times do
  t = Thread.new { churn }
  puts t.value
  GC.start
end
puts "end"
