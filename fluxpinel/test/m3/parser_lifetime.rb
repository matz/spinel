x = 7
b = binding
fn = eval("# encoding: ASCII-8BIT\n# comment\n-> { [x, __FILE__, __LINE__, __ENCODING__.name] }", b, "saved.rb", 41)
eval("def saved_line\n  __LINE__\nend", b, "method.rb", 12)
100.times { |i| eval("x + #{i}", b) }
GC.start
p fn.call, fn.source_location
p saved_line, method(:saved_line).source_location
begin
  eval("x + )", b, "broken.rb", 55)
rescue SyntaxError => error
  p error.message.include?("broken.rb:55")
end
p fn.call
# the lines of the events of a method and a Proc whose text was parsed before
eval("def traced(x)\n  return x if x > 1\n  x\n\nend\ntraced_proc = proc do\n  2\nend\n$traced = traced_proc", b, "traced.rb", 30)
100.times { |i| eval("x - #{i}", b) }
GC.start
events = []
point = TracePoint.new(:call, :return, :b_call, :b_return) { |t| events << [t.event, t.path, t.lineno] if t.path == "traced.rb" }
point.enable do
  traced(1)
  traced(2)
  $traced.call
end
p events
