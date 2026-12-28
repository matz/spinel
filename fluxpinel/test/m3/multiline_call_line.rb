# frozen_string_literal: true

class Box
  def m(*); [caller_locations(1, 1).first.lineno, caller(1, 1).first.sub(/\A.*:/, "")]; end
  def [](*); caller_locations(1, 1).first.lineno; end
  def +(*); caller_locations(1, 1).first.lineno; end
  def boom; raise "boom"; end
end

b = Box.new

p lambda_end_call: -> do
  [caller_locations(1, 1).first.lineno, caller(1, 1).first.split(":")[1].to_i]
end.call

p lambda_next_call: -> do
  [caller_locations(1, 1).first.lineno, caller(1, 1).first.split(":")[1].to_i]
end
  .call

p lambda_shorthand: -> do
  caller_locations(1, 1).first.lineno
end
  .()

p recv_next_method: b
  .m(
    1
  )

p recv_next_aref: b
  .[](
    1
  )

p recv_next_bracket: b[
  1
]

p recv_next_op: b +
  1

p recv_next_op2: b
  .+
  1

begin
  b
    .boom
rescue => e
  p bt_lines: [e.backtrace_locations[0].lineno, e.backtrace_locations[1].lineno,
               e.backtrace[0].split(":")[1].to_i, e.backtrace[1].split(":")[1].to_i]
end
