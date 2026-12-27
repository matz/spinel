# A send of a run-time name with a literal block, in a program with its own Data.define.
def Data.define
  nil
end
name = [:puts, :print][ARGV.size]
send(name) { }
send(name, "a") { raise "not run" }
p Data.define { raise "not run" }
