# spinel: not-cruby -- the spinel-native FFI DSL; the .expected is authored
# A native_func declared to answer `:runtime` (Fluxpinel.eval_with,
# Fluxpinel.call) may hand back an object of the program's that the runtime
# was given: a call on its answer has the arms of the program's classes. A
# plain `:any` answers a builtin value, as JSON.parse's does (#10303).
module Back
  native_func :back, [:any], :runtime, "sp_arr_forward"
end

class Cmd
  def initialize(n) = @n = n
  def name = @n
  def ran? = @n == "a"
end

class Job
  def initialize(id) = @id = id
  def name = "job #{@id}"
end

r = Back.back(Cmd.new("a"))
p r.respond_to?(:ran?)
p r.name
puts "handled" if r.respond_to?(:ran?) && r.ran?

[Cmd.new("b"), Job.new(7), "str", 3].each do |x|
  y = Back.back(x)
  puts y.respond_to?(:name) ? y.name : y.inspect
end
