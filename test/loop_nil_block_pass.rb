# (ends the program if a loop does not return)
Thread.new { sleep 20; puts "watchdog: a loop did not return"; $stdout.flush; exit!(1) }

pr = nil
e = loop(&pr)
p e.class
p e.size

def run(blk) = loop(&blk)
p run(nil).class

n = 0
loop(&proc { n += 1; raise StopIteration if n == 3 })
p n
