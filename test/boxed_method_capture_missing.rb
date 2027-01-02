# `o.method(:m)` where o may hold an object that has m and a Symbol, a Proc, a Regexp or a MatchData that has none:
# the NameError is the capture's, and a name they do have is still captured.
class Row
  def zone = :row
  def name = :row_name
  def call(*) = :row_call
  def source = :row_source
  def begin(n) = n
end
def grab(o, show)
  m = yield(o)
  puts "#{show}: #{m.call}"
rescue NameError => e
  puts "#{show}: #{e.class} #{e.message}"
end
values = [Row.new, :k, proc { :ran }, /a+/, "baab".match(/a+/)]
shows = %w[row symbol proc regexp match]
values.each_with_index { |o, i| grab(o, shows[i]) { |v| v.method(:zone) } }
values.each_with_index { |o, i| grab(o, shows[i]) { |v| v.method(:name) } }
values.each_with_index { |o, i| grab(o, shows[i]) { |v| v.method(:call) } }
values.each_with_index { |o, i| grab(o, shows[i]) { |v| v.method(:source) } }
p values[4].method(:begin).call(0)
