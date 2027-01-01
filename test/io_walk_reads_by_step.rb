# A walk of an IO's each_line, each_char or each_byte Enumerator reads the IO
# as its block runs: lineno and pos are the step's, and the block may read on.
PATH = "io_walk_reads_by_step.#{Process.pid}.txt"
File.binwrite(PATH, "a\nb\nc\nd\n")

def open_it = File.open(PATH) { |f| yield f }

begin
  open_it { |f| f.each_line.with_index { |l, i| p [l, i, f.lineno, f.pos] } }
  open_it { |f| f.each_line.with_index(1) { |l, i| p [l, i, f.gets] } }
  open_it { |f| f.each_line(chomp: true).each_with_index { |l, i| p [l, i, f.lineno] } }
  open_it { |f| p f.each_line.with_index { |l, i| break [l, i] if i == 1 }, f.lineno, f.gets }
  open_it { |f| p f.each_line.map { |l| [l, f.lineno] } }
  open_it { |f| p f.each_line.with_index.map { |l, i| [l, i, f.lineno] } }
  open_it { |f| p f.each_line.select { |l| f.lineno == 2 } }
  open_it { |f| p f.each_line.each_with_object([]) { |l, a| a << f.lineno } }
  open_it { |f| f.each_char.with_index { |c, i| p [c, i, f.pos] if i < 3 } }
  open_it { |f| p f.each_char.with_index { |c, i| break i if c == "b" }, f.pos }
  open_it { |f| f.each_byte.with_index { |b, i| p [b, i, f.pos] if i < 3 } }
  open_it do |f|
    lines = f.each_line
    lines.with_index { |l, i| p [l, i, f.lineno] }
  end
  # the offset is made an Integer ahead of the walk
  open_it { |f| f.each_line.with_index(1.5) { |l, i| p [l, i] if i < 3 } }
  open_it { |f| p f.each_line.with_index(nil) { |l, i| break i if l == "b\n" } }
  open_it do |f|
    f.each_line.with_index("x") { |l, i| p [l, i] }
  rescue TypeError => e
    p e.message, f.gets
  end
  # an offset by a splat, and one whose to_int is private
  class Four
    private def to_int = 4
  end
  none, two, many = [], [2], [1, 2]
  open_it { |f| p f.each_char.with_index(*two) { |c, i| break [c, i] if i == 3 }, f.pos }
  open_it { |f| p f.each_byte.with_index(*none) { |b, i| break if i == 1 }, f.pos }
  open_it { |f| f.each_line.with_index(Four.new) { |l, i| p [l, i] if i < 6 } }
  open_it { |f| p f.each_char.with_index(Four.new) { |c, i| break i } }
  # ...and one that answers to_int by method_missing alone
  class Missing
    def method_missing(name, *args) = name == :to_int ? 7 : super
  end
  open_it { |f| f.each_line.with_index(Missing.new) { |l, i| p [l, i] if i < 9 } }
  # ...and a BasicObject, which has no conversion
  class Bare < BasicObject; end
  begin
    open_it { |f| f.each_line.with_index(Bare.new) { |l, i| p [l, i] } }
  rescue TypeError => e
    p e.message
  end
  begin
    open_it { |f| f.each_line.with_index(*many) { |l, i| break i } }
  rescue ArgumentError => e
    p e.message
  end
  # a String's walk beside them
  text = "x\ny\n"
  p text.each_line.with_index { |l, i| p [l, i] }
  p text.each_char.with_index { |c, i| break c if i == 2 }
  p text.each_char.with_index(1.5) { |c, i| break i if c == "y" }
  p text.each_line.with_index(*two) { |l, i| break i if l == "y\n" }
  # ...and one of self, in a method of a String
  class Word < String
    def first(*off) = each_char.with_index(*off) { |c, i| break [c, i] }
    def last(*off) = each_line.with_index(*off) { |l, i| break [l, i] }
    def byte(*off) = each_byte.with_index(*off) { |b, i| break [b, i] }
  end
  word = Word.new("xy")
  p word.first(3), word.last, word.byte(*two), text.each_char.with_index(*two) { |c, i| break i }
  # ...and one with `&.`, of nil
  gone = [nil, text][none.size]
  p gone&.each_char&.with_index(*none) { break :x }, gone&.each_byte&.with_index(*two) { break :x }
  p gone&.each_line&.with_index(*none) { break :x }, gone&.each_codepoint&.with_index(*two) { break :x }
  p gone&.each_char&.with_index(*["x"]) { break :x }
  # ...and a nil raises ahead of an offset that has no conversion
  [-> { gone.each_char.with_index("x") { break :x } }, -> { gone.each_byte.with_index("x") { break :x } },
   -> { gone.each_line.with_index(*["x"]) { break :x } }, -> { gone&.each_codepoint.with_index(*["x"]) { break :x } },
   -> { gone&.each_char.with_index(*many) { break :x } }, -> { gone.each_byte.with_index(*many) { break :x } },
   -> { gone.each_line.with_index(*many) { break :x } }, -> { gone&.each_codepoint.with_index(*many) { break :x } },
   -> { text.each_char.with_index(*many) { break :x } }].each do |walk|
    walk.call
  rescue NoMethodError, TypeError, ArgumentError => e
    p e.class
  end
ensure
  File.delete(PATH)
end
