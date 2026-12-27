# puts and print of a splat by a bare call while the program reassigns $stdout
require 'stringio'

def say(*a) = puts(*a)
def pr(*a) = print(*a)
def pf(*a) = printf(*a)

def cap
  old = $stdout
  $stdout = StringIO.new
  yield
  $stdout.string
ensure
  $stdout = old
end

p(cap { say(1, [2, [3]], nil) })
p(cap { say })
p(cap { pr('a', 1, nil) })
p(cap { pf('%d-%s', 1, 'x') })
p(cap { puts(0, *[1, 2], 3) })
p(cap { print(0, *%w[a b], *[], :c) })
p(cap { puts(*nil) })
p(cap { puts(*{ a: 1 }) })
p(cap { puts(*(1..3)) })
p(cap { Kernel.puts(*[4, 5]) })
say 'x', ['y', 1.5]
pr 'z', "\n"

class Upcase
  def write(*s)
    STDOUT.write(*s.map { |x| x.to_s.upcase })
  end

  def puts(*a) = write(*a.map { |x| "#{x}\n" })
  def print(*a) = write(*a)
end
$stdout = Upcase.new
say 'up', 'case'
pr 'pr', "\n"
$stdout = STDOUT

class Own
  def puts(*a) = Kernel.p([:own, a])
  def go(*a) = puts(*a)
end
Own.new.go(1, 2)
