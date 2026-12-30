# A Struct made by its own `[]`, also through another constant, gives its member the Symbol passed.
Named = Struct.new(:run)
Alias = Named
Picked = [Named].first
def on(step, value)
  run = step.run
  run ? run.to_proc.call(value) : "none"
end
puts on(Named[:upcase], "a")
puts on(Alias[:downcase], "B")
puts on(Picked[:reverse], "abc")
puts on(Named[nil], "x")
