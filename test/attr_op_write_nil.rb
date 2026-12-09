# `n.x ||= v` and its kin on nil are the reader and the writer call: nil's own
# readers answer, a missing one raises, and a top-level def is private
def try
  yield
rescue NoMethodError, TypeError => e
  puts e.message
end

def row = 5

n = nil
p(n.to_s ||= 1)
n.to_a ||= 2
try { n.to_s &&= 2; p 0 }
try { n.to_s += 1; p 0 }
try { n.inspect &&= 2; p 0 }
try { n.row ||= 2; p 0 }
try { n.row &&= 2; p 0 }
try { n.row += 2; p 0 }
try { nil.row ||= 2; p 0 }
try { n.col ||= 2; p 0 }

class Win
  attr_accessor :col
  def initialize(w = nil) = @win = w
  def up = @win.col ||= 3
  def add = (@win.col += 1; @win.col)
end
try { Win.new.up }
p Win.new(Win.new).up
w = Win.new
w.col = 1
p Win.new(w).add

class NilClass
  def depth = nil
  def depth=(v)
    puts "depth #{v}"
  end
end
n.depth ||= 4
p(n.depth ||= 5)
