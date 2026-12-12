# ARGF's gets, readline, readlines and to_a read under the separator, limit
# and chomp: they are given, going on from one file to the next, and a
# separator of nil reads the rest of one file. Run with test/argf_input.txt
# twice. The arguments were dropped: each read answered a whole line.
p ARGF.gets("l")
p ARGF.readline(3)
p ARGF.gets("o", chomp: true)
p ARGF.to_a("l", 2)
ARGV.replace(["test/argf_input.txt", "test/argf_input.txt"])
p ARGF.readlines(nil)
ARGV.replace(["test/argf_input.txt"])
p ARGF.readline("", chomp: true)
begin
  ARGF.readline("x")
rescue EOFError => e
  p e.message
end
