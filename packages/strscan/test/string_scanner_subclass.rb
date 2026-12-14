# A program's subclass of StringScanner: its instance is a scanner with its
# own instance variables, StringScanner's methods reach it, and `super`
# reaches StringScanner's (initialize, pos=), as a line-tracking scanner
# written in kramdown's way uses them.
require 'strscan'

class LineScanner < StringScanner
  attr_reader :start_line_number

  def initialize(string, start_line_number = 1)
    super(string)
    @start_line_number = start_line_number
  end

  def current_line_number
    @start_line_number + string.byteslice(0, pos).count("\n")
  end
end

scanner = LineScanner.new("hello\nworld", 10)
scanner.scan_until(/world/)
puts scanner.current_line_number
p scanner.is_a?(StringScanner), scanner.class, scanner.class.superclass
p scanner.eos?, scanner.matched, scanner.pre_match
p scanner.respond_to?(:scan), scanner.respond_to?(:current_line_number)

module Utils
  class StringScanner < ::StringScanner
    attr_reader :start_line_no

    def initialize(string, start_line_no = 1)
      super(string)
      @start_line_no = start_line_no
      @previous_pos = 0
      @previous_line_number = @start_line_no
    end

    def start_line_no=(new_start_line_no)
      @start_line_no = new_start_line_no
      @previous_pos = 0
      @previous_line_number = new_start_line_no
    end

    def pos=(pos)
      if self.pos > pos
        @previous_pos = 0
        @previous_line_number = @start_line_no
      end
      super
    end

    def save_pos
      [pos, @previous_pos, @previous_line_number]
    end

    def revert_pos(data)
      self.pos = data[0]
      @previous_pos, @previous_line_number = data[1], data[2]
    end

    def current_line_number
      strscan = ::StringScanner.new(string)
      strscan.pos = @previous_pos
      old_pos = pos + 1
      @previous_line_number += 1 while strscan.skip_until(/\n/) && strscan.pos <= old_pos
      @previous_pos = (eos? ? pos : pos + 1)
      @previous_line_number
    end
  end
end

s = Utils::StringScanner.new("line 1\nline 2\nline 3\nline 4", 5)
p s.current_line_number
s.scan_until(/2/)
p s.current_line_number
saved = s.save_pos
s.skip_until(/4/)
p s.current_line_number
s.revert_pos(saved)
p s.pos, s.current_line_number
s.pos = 0
p s.current_line_number
s.start_line_no = 1
s.scan(/line/)
p s.current_line_number, s.start_line_no

# beside plain scanners in one value
all = [StringScanner.new("ab"), LineScanner.new("cd\n", 3)]
all.each { |x| x.scan(/./); p [x.class, x.pos, x.rest] }
p LineScanner.new("x\ny\n", 2).tap { |l| l.skip_until(/y/) }.current_line_number

# a copy is an instance of the subclass with its instance variables
class Counted < StringScanner
  def initialize(s, n = 1)
    super(s)
    @n = n
  end
  attr_reader :n
end
k = Counted.new("abc def", 7)
k.scan(/abc/)
d = k.dup
p d.class, d.pos, d.n, d.rest
d.scan(/ d/)
p k.pos, d.pos
k.freeze
p k.clone.frozen?, k.clone.n, k.dup.frozen?
v = [Counted.new("xy", 2), 1][0]
v.scan(/x/)
w = v.dup
p w.class, w.pos, w.n
p k, Counted.new("q"), Utils::StringScanner.new("")
