# io.winsize = with sizes whose types only the run time knows
require 'pty'
require 'io/console'
m, s = PTY.open
a, b = [30, "x"][0], [40, "x"][0]
m.winsize = [a, b]
p s.winsize
x = [m, 1][0]
x.winsize = [a, 50]
p s.winsize
m.winsize = [a, b, 0, 0]
p s.winsize
size = [[12, 34], nil][0]
m.winsize = size
p s.winsize
class Term
  def initialize(io, rows: nil, cols: nil)
    sz = rows ? nil : [24, 80]
    @io, @rows, @cols = io, rows || sz[0], cols || sz[1]
  end
  def set = @io.winsize = [@rows, @cols]
end
p Term.new(m).set, s.winsize
p Term.new(m, rows: 5, cols: 6).set, s.winsize
def try
  yield
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
try { m.winsize = [[1, "q"][1], b] }
try { m.winsize = [a] }
try { m.winsize = [5, 1][0] }
try { m.winsize = [nil, 1][0] }
try { m.winsize = [["ab"], "ab"][1] }
m.winsize = [a, [nil, 1][0]]
p s.winsize
m.winsize = [[7.9, "x"][0], b]
p s.winsize
