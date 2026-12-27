# The last match of the main thread keeps its subject while another thread
# collects. The subject is a String that the program built with `<<` and
# froze, and nothing else refers to it after the match.
def subject(n)
  s = +""
  s << ("a" * 60) << " in main #{n}"
  s.freeze
end

def churn
  a = []
  20000.times { |i| a << "x#{i}" * 3 }
  a.size
end

puts subject(ARGV.size)[/in (\w+) .*/]
t = Thread.new { churn }
puts t.value
GC.start
puts $~[0]
puts $1
puts $~.pre_match.size
puts $~.post_match.empty?
