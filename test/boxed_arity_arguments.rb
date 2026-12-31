# A boxed call evaluates arguments in order, even when the class
# rejects the count. An exception from an argument wins.
def calls(k)
  s = [+"ab", 1][k]
  log = []
  begin
    s.<<((log << :first; 1), (log << :second; 2)) { 1 }
  rescue => e
    p e.class
  end
  begin
    s.<<((log << :start; 1), (log << :stop; raise "argument"; 2))
  rescue => e
    p e.class
  end
  p log
end
calls(ARGV.size)
calls(ARGV.size + 1)

def count(k)
  x = [+"ab", {1 => 2}][k]
  begin
    p x.count((puts "one"; "a"), (puts "two"; "b"))
  rescue => e
    p e.class
  end
end
count(ARGV.size)
count(ARGV.size + 1)
