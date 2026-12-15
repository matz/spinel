# A method whose value something reads keeps it, however that read reaches
# it: assigned, through another method's answer or a return, by a block
# whose value is kept, by a safe navigation, by an interpolation, by super,
# by a send or a Method object, or by the runtime (an exception's message);
# the getter of `x.m ||= v`, an alias's name, a `return` in a block. And one
# whose value nothing reads keeps it where the runtime may call it with no
# call of the program's: named as a core method (`write`), an instance method
# of a module (one a core class may mix in), one whose declared container
# return the run time checks (`-> Hash[...]` on an untyped value).
class Md
  def initialize
    @vals = []
  end

  attr_reader :vals

  def add(v)
    @vals << v
  end
end

module Exp
  def self.meta(md, r)
    md.add(r.to_s) if r < 1.0
  end

  def self.wrap(md, r) = meta(md, r)

  def self.ret(md, r)
    return meta(md, r) if r > 0.0
    nil
  end

  def self.sent(md, r)
    md.add("sent") if r < 1.0
  end

  def self.made(md, r)
    md.add("made") if r < 1.0
  end

  #: (untyped x) -> Hash[String, String]
  def self.seeded(x)
    x
  end
end

class Base
  def go(n)
    @n = n if n > 1
  end
end

class Kid < Base
  def go(n) = super
end

class Log
  def initialize = @lines = []
  attr_reader :lines

  def write(s)
    @lines << s if s
  end

  def cur = (@lines.last if @lines.size > 0)
  attr_writer :cur
  alias last_line cur

  def first_big(xs)
    xs.each { |x| return @lines << x if x > 5 }
    nil
  end
end

module Tally
  def bump(n)
    (@n ||= []) << n if n > 0
  end
end

class Counter
  include Tally
end

class Oops < StandardError
  def message
    "oops #{@why}" if @why.nil?
  end
end

md = Md.new
x = Exp.meta(md, 0.5)
p x
p Exp.wrap(md, 2.0)
p Exp.ret(md, 0.25).size
[0.1].map { |r| Exp.meta(md, r) }.each { |v| p v.size }
p Exp.meta(md, 0.75)&.size
puts "#{Exp.meta(md, 0.3)}"
p Kid.new.go(5)
p Kid.new.go(0)
p Exp.send(:sent, md, 0.5).size
p Exp.method(:made).call(md, 0.5).size
begin
  raise Oops
rescue Oops => e
  p e.detailed_message
end
p md.vals.size
log = Log.new
log.write("a")
log.cur ||= "z"
p log.last_line
p log.first_big([1, 9]).size
Counter.new.bump(2)
Exp.seeded({"k" => "v"})
