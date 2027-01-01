# A bare `method(:puts)` names the method self's class defines, before Kernel's

class Printer
  def puts(x) = Kernel.puts("P#{x}")
  def capture = method(:puts)
  def each_line = [1, 2].each(&method(:puts))
  def in_block = [3].each { |x| method(:puts).call(x) }
  def on(other) = other.instance_eval { method(:puts) }
end

class Child < Printer
  def puts(x) = Kernel.puts("C#{x}")
end

class Plain
  def each_line = [4].each(&method(:puts))
end

[Printer.new, Child.new].each do |pr|
  pr.each_line
  pr.in_block
  pr.capture.call(5)
  p pr.capture.owner
end
Plain.new.each_line
Printer.new.on(Plain.new).call(6)

class Numbers
  def Integer(x) = [:own, x]
  def convert(list) = list.map(&method(:Integer))
end
p Numbers.new.convert(%w[1 2])

module Loud
  def format(*a) = [:loud, a]
  def formatter = method(:format)
end

class Radio
  include Loud
end
p Radio.new.formatter.call("%d", 1)

class Tool
  def self.puts(x) = Kernel.puts("T#{x}")
  def self.each_line = [7].each(&method(:puts))
  def each_line = [8].each(&method(:puts))
end
Tool.each_line
Tool.new.each_line

class Reopened
  def capture = method(:puts)
end
Reopened.new.capture.call(9)
class Reopened
  def puts(x) = Kernel.puts("R#{x}")
end
Reopened.new.capture.call(9)
