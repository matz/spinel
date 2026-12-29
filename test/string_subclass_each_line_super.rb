# A super into String#each_line or #lines from a class under String.
class Bare < String
  def each_line = super
  def lines = super
end
class Block < String
  def each_line(&b) = super(&b)
end
class Args < String
  def each_line(sep = $/, chomp: false, &b) = super
  def lines(sep = $/, chomp: false) = super
end
class Up < Block
  def each_line
    n = 0
    super { |l| n += 1; yield l.upcase }
    n
  end
end

text = "ab\ncbd\n"
Bare.new(text).each_line { |l| p l }
p Bare.new(text).each_line.to_a, Bare.new(text).lines
[Bare.new("x\ny"), Block.new("u\nv"), "w\nz"].each { |s| s.each_line { |l| p l } }
Block.new("one").each_line { |l| p l, l.class }
p Block.new(text).each_line { |l| break l }
Args.new(text).each_line { |l| p l }
Args.new(text).each_line(chomp: true) { |l| p l }
Args.new(text).each_line("b") { |l| p l }
p Args.new(text).lines, Args.new(text).lines("b", chomp: true)
p Up.new(text).each_line { |l| p l }

module Chomped
  def each_line(chomp: true, &b) = super
end
class Mixed < String
  include Chomped
end
Mixed.new(text).each_line { |l| p l }
