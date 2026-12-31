# Compiled with --defer-refusals: a splat (hash splat or typed-array splat)
# passed to a non-gathering arm (such as a synthesized compiler_state_set_*)
# on a poly receiver must be refused at compile time rather than letting
# cplan_arm_args_fit drop the arm and fall through to NoMethodError at run
# time. Without the flag it is refused.
# spinel: defer-refusals: 3:start true true after
class State
  compiler_state_str :label
end

class Other
  def compiler_state_set_int(*args) = args.size
  def compiler_state_set_str(*args) = args.size
end

puts "start"
begin
  st = [State.new, Other.new][0]
  st.compiler_state_set_int(*{"@count" => 4, "@label" => "x"})
rescue NotImplementedError => e
  puts e.message.include?("a splat into this parameter list")
end
begin
  args = ["@label", "x"]
  args << "z" if ARGV.size > 99
  st = [State.new, Other.new][0]
  st.compiler_state_set_str(*args)
rescue NotImplementedError => e
  puts e.message.include?("a splat into this parameter list")
end
puts "after"
proc { "a" }.ruby2_keywords
puts "not reached"
