# An error after a walk of a file that stopped early has a trace of its own
def lines(e) = e.backtrace.map { |l| l[/:(\d+):in/, 1].to_i }
def t
  yield
rescue Exception => e
  p e.class, lines(e), e.backtrace_locations&.size
end

def keyword(a: 1) = a

File.foreach(__FILE__).first(2)
t { keyword({}) }
File.foreach(__FILE__).first
t { raise "x" }
File.open(__FILE__) { |f| f.each_line.first(1) }
t { Integer("z") }
File.foreach(__FILE__).take(1)
t { [].each.next }
File.foreach(__FILE__).first(1)
t { raise StopIteration }
File.foreach(__FILE__).first(1)
t { File.foreach("/nothing/there") { } }
File.foreach(__FILE__).first(1)
t { File.foreach(__FILE__) { Integer("z") } }
