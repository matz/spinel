# A trap's block that sends its own signal: the delivery waits for the block
# to end and runs right after it, before the `kill` outside returns.
n = 0
trap(:USR1) do
  k = (n += 1)
  puts "in #{k}"
  Process.kill(:USR1, $$) if k < 4
  puts "out #{k}"
end
Process.kill(:USR1, $$)
p n

# a block that leaves by a raise: the delivery it sent runs later
n = 0
trap(:USR1) do
  n += 1
  if n == 1
    Process.kill(:USR1, $$)
    raise "boom"
  end
end
begin
  Process.kill(:USR1, $$)
rescue => e
  p e.message
end
sleep 0.01
p n

# one that stops listening gets no more
n = 0
trap(:USR1) do
  n += 1
  trap(:USR1, "IGNORE")
  Process.kill(:USR1, $$)
end
Process.kill(:USR1, $$)
p n
