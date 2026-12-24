# A rescued exception's #backtrace and #cause are its own class's.
class My < StandardError
  def initialize(m, at = "here")
    super(m)
    @at = at
  end
  def backtrace = [@at, "x"]
  def cause = :mine
end
class Sub < My; end
class Num < StandardError
  def backtrace = 7
end
class Plain < StandardError; end

def show(e)
  p e.backtrace.class, e.cause
end

[My, Sub, Num, Plain].each do |k|
  begin
    raise k, "a"
  rescue => e
    show(e)
    p e.backtrace unless k == Plain
  end
end
show(Plain.new("p"))
begin
  begin
    raise "first"
  rescue
    raise Plain, "second"
  end
rescue => e
  p e.cause, e.cause&.message, e.backtrace.first.class
end
begin
  Integer("q")
rescue => e
  puts e.backtrace.class, e.cause.inspect
end
