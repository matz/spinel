# spinel: share
# x.method(:name) of a method every exception has, where only exceptions reach
# x, is the exception's own, though a class that is no exception, or another
# exception class, defines the name too.
class Report
  def backtrace = []
  def full_message(highlight: false) = "report"
  def inspect = "#<Report>"
end
class Failure < StandardError; end
class Detailed < StandardError
  def detailed_message(highlight: false) = "detailed"
end

def trace(e) = e.method(:backtrace)
def text(e) = e.method(:full_message).call(highlight: false)
def seen(e) = e.public_method(:inspect)
def mark(e, lines) = e.method(:set_backtrace).call(lines)
def shower(e) = e.method(:display)
def long(e) = e.method(:detailed_message)

[RuntimeError, Failure].each do |k|
  begin
    raise k, "m"
  rescue => e
    p trace(e).call.class, text(e).include?("m"), seen(e).call, long(e).call
    p mark(e, ["app.rb:1"]), e.backtrace, trace(e).name
    shower(e).call
    puts
  end
end
r = Report.new
p r, r.backtrace, r.full_message
begin
  raise Detailed, "m"
rescue => e
  p e.message
end
